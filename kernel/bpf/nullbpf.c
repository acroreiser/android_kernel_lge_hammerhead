/* nullbpf: bpf(2) ABI emulation without an interpreter/JIT for < 4.9 kernels.
 * Built into the kernel. Programs are accepted and "attached" but never run. */
#include <linux/version.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/syscalls.h>
#include <linux/anon_inodes.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/namei.h>
#include <linux/mount.h>
#include <linux/pagemap.h>
#include <linux/kobject.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/mm.h>
#include <linux/poll.h>
#include <linux/uaccess.h>
#include <linux/jhash.h>
#include <linux/log2.h>
#include <linux/mutex.h>
#include <linux/list.h>
#include <linux/cred.h>
#include <linux/sched.h>
#include <linux/netdevice.h>
#include <linux/nsproxy.h>

#ifdef CONFIG_BPF_SYSCALL
#error "disable CONFIG_BPF_SYSCALL"
#endif

#define BPF_FS_MAGIC 0xcafe4a11
#define MAX_BYTES (8u << 20)
#define NBUCKETS 256

enum { MAP_CREATE, LOOKUP, UPDATE, DELETE, NEXT_KEY, PROG_LOAD, OBJ_PIN,
	OBJ_GET, PROG_ATTACH, PROG_DETACH, TEST_RUN, PROG_NEXT_ID,
	MAP_NEXT_ID, PROG_BY_ID, MAP_BY_ID, OBJ_INFO, PROG_QUERY,
	RAW_TP_OPEN, BTF_LOAD, MAP_FREEZE = 22, LINK_CREATE = 28,
	LINK_UPDATE = 29, ENABLE_STATS = 32, PROG_BIND_MAP = 35 };
enum { T_HASH = 1, T_ARRAY = 2, T_PERCPU_HASH = 5, T_PERCPU_ARRAY = 6,
	T_LRU_HASH = 9, T_LRU_PERCPU_HASH = 10, T_LPM = 11, T_DEVMAP = 14,
	T_DEVMAP_HASH = 25, T_RINGBUF = 27 };
enum kind { O_MAP, O_PROG, O_MISC };

struct elem { struct elem *next; u8 data[0] __aligned(8); };

struct obj {
	atomic_t ref;
	struct list_head node;
	enum kind kind;
	u32 id, type, key_size, val_size, slot, max, flags, count, insn_cnt;
	char name[16];
	bool array, frozen;
	u8 *mem;		/* array storage or ringbuf area */
	struct elem **b;	/* hash buckets */
};

struct attach {
	struct list_head node;
	struct inode *target;
	u32 type, flags;
	struct obj *prog;
};

static DEFINE_MUTEX(lock);	/* one big lock: this is a stub */
static LIST_HEAD(objs);
static LIST_HEAD(attached);
static u32 next_id;
static DECLARE_WAIT_QUEUE_HEAD(rb_wait);

struct info_map {
	u32 type, id, key_size, value_size, max_entries, map_flags;
	char name[16];
};
struct info_prog {
	u32 type, id; u8 tag[8]; u32 jited_len, xlated_len;
	u64 jited, xlated, load_time; u32 uid, nr_maps; u64 map_ids;
	char name[16];
};

union attr {
	struct { u32 type, key_size, value_size, max, flags, inner, numa;
		 char name[16]; } map;
	struct { u32 fd, pad; u64 key, value, flags; } elem;
	struct { u32 type, insn_cnt; u64 insns, license; u32 log_level, log_size;
		 u64 log_buf; u32 kver, flags; char name[16]; } load;
	struct { u64 path; u32 fd, flags; } pin;
	struct { u32 target, prog, type, flags; } att;
	struct { u32 target, type, qflags, aflags; u64 ids; u32 cnt; } query;
	struct { u32 id, next, flags; } id;
	struct { u32 fd, len; u64 info; } info;
	u8 raw[128];
};

#define uptr(x) ((void __user *)(unsigned long)(x))

/* ---------- objects ---------- */

static void obj_put(struct obj *o)
{
	u32 i;

	if (!atomic_dec_and_mutex_lock(&o->ref, &lock))
		return;
	list_del(&o->node);
	mutex_unlock(&lock);
	if (o->b)
		for (i = 0; i < NBUCKETS; i++)
			while (o->b[i]) {
				struct elem *e = o->b[i];
				o->b[i] = e->next;
				kfree(e);
			}
	kfree(o->b);
	vfree(o->mem);
	kfree(o);
}

static struct obj *obj_new(enum kind kind, u32 type)
{
	struct obj *o = kzalloc(sizeof(*o), GFP_KERNEL);

	if (o) {
		atomic_set(&o->ref, 1);
		o->kind = kind;
		o->type = type;
		INIT_LIST_HEAD(&o->node);
	}
	return o;
}

static void obj_publish(struct obj *o)
{
	mutex_lock(&lock);
	o->id = ++next_id;
	list_add_tail(&o->node, &objs);	/* sorted by id */
	mutex_unlock(&lock);
}

static const struct file_operations obj_fops;

/* consumes one reference */
static int obj_fd(struct obj *o, int flags)
{
	int fd = anon_inode_getfd("nullbpf", &obj_fops, o, flags | O_CLOEXEC);

	if (fd < 0)
		obj_put(o);
	return fd;
}

/* kind < 0: any kind; mode: required FMODE_* bits */
static struct obj *obj_get_fd(u32 fd, int kind, fmode_t mode)
{
	struct file *f = fget(fd);
	struct obj *o = ERR_PTR(-EBADF);

	if (!f)
		return o;
	if (f->f_op != &obj_fops)
		o = ERR_PTR(-EINVAL);
	else if ((f->f_mode & mode) != mode)
		o = ERR_PTR(-EPERM);
	else {
		o = f->private_data;
		if (kind >= 0 && o->kind != kind)
			o = ERR_PTR(-EINVAL);
		else
			atomic_inc(&o->ref);
	}
	fput(f);
	return o;
}

static int obj_release(struct inode *i, struct file *f)
{
	obj_put(f->private_data);
	return 0;
}

/* ringbuf: consumer page, producer page, data. Nothing is ever produced. */
static int obj_mmap(struct file *f, struct vm_area_struct *vma)
{
	struct obj *o = f->private_data;

	if (o->kind != O_MAP || o->type != T_RINGBUF)
		return -EINVAL;
	if ((vma->vm_flags & VM_WRITE) &&
	    (vma->vm_pgoff || vma->vm_end - vma->vm_start != PAGE_SIZE))
		return -EPERM;
	return remap_vmalloc_range(vma, o->mem, vma->vm_pgoff);
}

static unsigned int obj_poll(struct file *f, poll_table *pt)
{
	poll_wait(f, &rb_wait, pt);
	return 0;
}

static const struct file_operations obj_fops = {
	.release = obj_release,
	.mmap = obj_mmap,
	.poll = obj_poll,
};

/* ---------- maps ---------- */

static long map_create(union attr *a)
{
	u32 t = a->map.type, ks = a->map.key_size, vs = a->map.value_size;
	u32 max = a->map.max;
	struct obj *o;
	long err = -ENOMEM;

	o = obj_new(O_MAP, t);
	if (!o)
		return -ENOMEM;
	o->key_size = ks;
	o->val_size = vs;
	o->slot = vs;
	o->max = max;
	o->flags = a->map.flags;
	memcpy(o->name, a->map.name, 15);

	err = -EINVAL;
	switch (t) {
	case T_RINGBUF:
		if (ks || vs || !is_power_of_2(max) || (max & ~PAGE_MASK) ||
		    max > MAX_BYTES)
			goto fail;
		o->mem = vmalloc_user(2 * PAGE_SIZE + 2 * (size_t)max);
		if (!o->mem)
			goto nomem;
		goto done;
	case T_DEVMAP: case T_DEVMAP_HASH:
		if (ks != 4 || (vs != 4 && vs != 8))
			goto fail;
		/* real kernel adds BPF_F_RDONLY_PROG; the loader checks it */
		o->flags |= 1u << 7;
		o->array = t == T_DEVMAP;
		break;
	case T_ARRAY: case T_PERCPU_ARRAY:
		o->array = true;
		if (ks != 4)
			goto fail;
		break;
	case T_LPM:
		if (ks < 5 || ks > 260)
			goto fail;
		break;
	case T_HASH: case T_PERCPU_HASH: case T_LRU_HASH:
	case T_LRU_PERCPU_HASH:
		break;
	default:
		goto fail;
	}
	if (!ks || ks > 512 || !vs || vs > 65536 || !max || max > MAX_BYTES)
		goto fail;
	if (t == T_PERCPU_ARRAY || t == T_PERCPU_HASH || t == T_LRU_PERCPU_HASH)
		o->slot = ALIGN(vs, 8) * num_possible_cpus();

	err = -E2BIG;
	if ((u64)(ALIGN(ks, 8) + ALIGN(o->slot, 8)) * max > MAX_BYTES)
		goto fail;
	if (o->array) {
		o->mem = vmalloc_user(ALIGN(o->slot, 8) * max);
		if (!o->mem)
			goto nomem;
	} else {
		o->b = kcalloc(NBUCKETS, sizeof(*o->b), GFP_KERNEL);
		if (!o->b)
			goto nomem;
	}
done:
	obj_publish(o);
	return obj_fd(o, O_RDWR);
nomem:
	err = -ENOMEM;
fail:
	kfree(o);
	return err;
}

static u32 bucket(struct obj *o, const void *key)
{
	return jhash(key, o->key_size, 0) % NBUCKETS;
}

static struct elem **find(struct obj *o, const void *key)
{
	struct elem **p = &o->b[bucket(o, key)];

	while (*p && memcmp((*p)->data, key, o->key_size))
		p = &(*p)->next;
	return p;
}

/* LPM key: u32 prefixlen + big-endian data; clear bits past the prefix */
static void lpm_mask(struct obj *o, u8 *key, u32 len)
{
	u32 i, n = o->key_size - 4;

	*(u32 *)key = len;
	for (i = 0; i < n; i++, len -= min(len, 8u))
		if (len < 8)
			key[4 + i] &= (u8)(0xff00 >> len);
}

#define VAL(o, e) ((e)->data + ALIGN((o)->key_size, 8))

/* called under lock; key/val are kernel copies */
static long map_locked(int cmd, struct obj *o, union attr *a, u8 *key, u8 *val)
{
	void __user *out = uptr(a->elem.value);
	struct elem **p, *e;
	u32 i = 0, stride = ALIGN(o->slot, 8);

	if (o->frozen && (cmd == UPDATE || cmd == DELETE))
		return -EPERM;

	if (o->array) {
		u32 idx = key ? *(u32 *)key : ~0u;

		switch (cmd) {
		case LOOKUP:
			if (idx >= o->max || (o->type == T_DEVMAP &&
				!*(u32 *)(o->mem + idx * stride)))
				return -ENOENT;
			return copy_to_user(out, o->mem + idx * stride, o->slot) ?
				-EFAULT : 0;
		case UPDATE:
			if (idx >= o->max)
				return -E2BIG;
			if (a->elem.flags == 1)
				return -EEXIST;
			memcpy(o->mem + idx * stride, val, o->slot);
			return 0;
		case DELETE:
			if (o->type != T_DEVMAP || idx >= o->max)
				return -EINVAL;
			memset(o->mem + idx * stride, 0, stride);
			return 0;
		case NEXT_KEY:
			idx = idx >= o->max ? 0 : idx + 1;
			if (idx >= o->max)
				return -ENOENT;
			return copy_to_user(out, &idx, 4) ? -EFAULT : 0;
		}
		return -EINVAL;
	}

	if (o->type == T_LPM && key) {
		u32 len = *(u32 *)key;

		if (len > (o->key_size - 4) * 8)
			return -EINVAL;
		lpm_mask(o, key, len);
		if (cmd == LOOKUP) {	/* longest prefix first */
			while (!*find(o, key) && len)
				lpm_mask(o, key, --len);
		}
	}
	p = key ? find(o, key) : NULL;
	e = p ? *p : NULL;

	switch (cmd) {
	case LOOKUP:
		if (!e)
			return -ENOENT;
		return copy_to_user(out, VAL(o, e), o->slot) ? -EFAULT : 0;
	case UPDATE:
		if (e && a->elem.flags == 1)
			return -EEXIST;
		if (!e && a->elem.flags == 2)
			return -ENOENT;
		if (!e) {
			if (o->count >= o->max)
				return -E2BIG;
			e = kzalloc(sizeof(*e) + ALIGN(o->key_size, 8) + stride,
				    GFP_KERNEL);
			if (!e)
				return -ENOMEM;
			memcpy(e->data, key, o->key_size);
			*p = e;
			o->count++;
		}
		memcpy(VAL(o, e), val, o->slot);
		return 0;
	case DELETE:
		if (!e)
			return -ENOENT;
		*p = e->next;
		kfree(e);
		o->count--;
		return 0;
	case NEXT_KEY:
		if (e) {
			i = bucket(o, key) + 1;
			e = e->next;
		}
		while (!e && i < NBUCKETS)
			e = o->b[i++];
		if (!e)
			return -ENOENT;
		return copy_to_user(out, e->data, o->key_size) ? -EFAULT : 0;
	}
	return -EINVAL;
}

/* 0 clears a devmap slot; devmap_hash rejects it */
static int check_ifindex(struct obj *o, u32 ifindex)
{
	int err = 0;

	if (!ifindex)
		return o->type == T_DEVMAP ? 0 : -EINVAL;
	rcu_read_lock();
	if (!dev_get_by_index_rcu(current->nsproxy->net_ns, ifindex))
		err = -EINVAL;
	rcu_read_unlock();
	return err;
}

static long map_op(int cmd, union attr *a)
{
	fmode_t mode = (cmd == UPDATE || cmd == DELETE) ? FMODE_WRITE : FMODE_READ;
	struct obj *o = obj_get_fd(a->elem.fd, O_MAP, mode);
	u8 *key = NULL, *val = NULL;
	long err = -EINVAL;

	if (IS_ERR(o))
		return PTR_ERR(o);
	if (o->type == T_RINGBUF || (cmd == UPDATE && a->elem.flags > 2))
		goto out;

	if (cmd != NEXT_KEY || a->elem.key) {
		err = -ENOMEM;
		key = kmalloc(o->key_size, GFP_KERNEL);
		if (!key)
			goto out;
		err = -EFAULT;
		if (copy_from_user(key, uptr(a->elem.key), o->key_size))
			goto out;
	}
	if (cmd == UPDATE) {
		err = -ENOMEM;
		val = kmalloc(o->slot, GFP_KERNEL);
		if (!val)
			goto out;
		err = -EFAULT;
		if (copy_from_user(val, uptr(a->elem.value), o->slot))
			goto out;
		if (o->type == T_DEVMAP || o->type == T_DEVMAP_HASH) {
			err = check_ifindex(o, *(u32 *)val);
			if (err)
				goto out;
		}
	}
	mutex_lock(&lock);
	err = map_locked(cmd, o, a, key, val);
	mutex_unlock(&lock);
out:
	kfree(key);
	kfree(val);
	obj_put(o);
	return err;
}

/* ---------- programs, ids, info ---------- */

static long prog_load(union attr *a)
{
	struct obj *o;

	if (!a->load.insn_cnt || a->load.insn_cnt > 1000000)
		return -E2BIG;
	o = obj_new(O_PROG, a->load.type);
	if (!o)
		return -ENOMEM;
	o->insn_cnt = a->load.insn_cnt;
	memcpy(o->name, a->load.name, 15);
	if (a->load.log_level && a->load.log_buf && a->load.log_size &&
	    put_user(0, (char __user *)uptr(a->load.log_buf))) {
		kfree(o);
		return -EFAULT;
	}
	obj_publish(o);
	return obj_fd(o, O_RDWR);
}

static long misc_fd(void)
{
	struct obj *o = obj_new(O_MISC, 0);

	if (!o)
		return -ENOMEM;
	obj_publish(o);
	return obj_fd(o, O_RDWR);
}

static long by_id(int cmd, union attr *a, union attr __user *ua)
{
	int kind = (cmd == PROG_NEXT_ID || cmd == PROG_BY_ID) ? O_PROG : O_MAP;
	bool next = cmd == PROG_NEXT_ID || cmd == MAP_NEXT_ID;
	struct obj *o, *found = NULL;
	u32 id = a->id.id;

	mutex_lock(&lock);
	list_for_each_entry(o, &objs, node) {
		if (o->kind != kind || (next ? o->id <= id : o->id != id))
			continue;
		if (next)
			id = o->id;
		else if (!atomic_inc_not_zero(&o->ref))
			continue;
		found = o;
		break;
	}
	mutex_unlock(&lock);
	if (!found)
		return -ENOENT;
	if (next)
		return put_user(id, &ua->id.next) ? -EFAULT : 0;
	return obj_fd(found, O_RDWR);
}

static long obj_info(union attr *a, union attr __user *ua)
{
	struct obj *o = obj_get_fd(a->info.fd, -1, 0);
	union { struct info_map m; struct info_prog p; } u;
	u32 len;
	long err = 0;

	if (IS_ERR(o))
		return PTR_ERR(o);
	memset(&u, 0, sizeof(u));
	if (o->kind == O_MAP) {
		u.m.type = o->type;
		u.m.id = o->id;
		u.m.key_size = o->key_size;
		u.m.value_size = o->val_size;
		u.m.max_entries = o->max;
		u.m.map_flags = o->flags;
		memcpy(u.m.name, o->name, 16);
		len = sizeof(u.m);
	} else if (o->kind == O_PROG) {
		u.p.type = o->type;
		u.p.id = o->id;
		u.p.xlated_len = o->insn_cnt * 8;
		u.p.jited_len = o->insn_cnt * 8;
		memcpy(u.p.name, o->name, 16);
		len = sizeof(u.p);
	} else {
		obj_put(o);
		return -EINVAL;
	}
	len = min(len, a->info.len);
	if (copy_to_user(uptr(a->info.info), &u, len) ||
	    put_user(len, &ua->info.len))
		err = -EFAULT;
	obj_put(o);
	return err;
}

/* ---------- attach state (needed for PROG_QUERY) ---------- */

static long attach_op(int cmd, union attr *a, union attr __user *ua)
{
	struct file *f = fget(a->att.target);
	struct attach *at, *tmp, *new = NULL;
	struct obj *prog = NULL;
	struct inode *ino;
	LIST_HEAD(dead);
	u32 n = 0, aflags = 0;
	long err = 0;

	if (!f)
		return -EBADF;
	ino = f->f_path.dentry->d_inode;

	if (cmd == PROG_ATTACH || (cmd == PROG_DETACH && a->att.prog)) {
		prog = obj_get_fd(a->att.prog, O_PROG, 0);
		if (IS_ERR(prog)) {
			fput(f);
			return PTR_ERR(prog);
		}
	}
	if (cmd == PROG_ATTACH) {
		new = kzalloc(sizeof(*new), GFP_KERNEL);
		if (!new) {
			obj_put(prog);
			fput(f);
			return -ENOMEM;
		}
	}

	mutex_lock(&lock);
	if (cmd == PROG_QUERY) {
		u32 __user *ids = uptr(a->query.ids);

		list_for_each_entry(at, &attached, node) {
			if (at->target != ino || at->type != a->query.type)
				continue;
			if (ids && n < a->query.cnt && put_user(at->prog->id, ids + n))
				err = -EFAULT;
			aflags = at->flags;
			n++;
		}
		if (!err && ids && n > a->query.cnt)
			err = -ENOSPC;
	} else {
		list_for_each_entry_safe(at, tmp, &attached, node) {
			if (at->target != ino || at->type != a->att.type)
				continue;
			if (cmd == PROG_ATTACH ?
			    (!(a->att.flags & 2) || at->prog == prog) :
			    (!prog || at->prog == prog))
				list_move(&at->node, &dead);
		}
		if (new) {
			ihold(ino);
			new->target = ino;
			new->type = a->att.type;
			new->flags = a->att.flags & 3;
			new->prog = prog;	/* keeps the reference */
			list_add_tail(&new->node, &attached);
			prog = NULL;
		} else if (list_empty(&dead)) {
			err = -ENOENT;
		}
	}
	mutex_unlock(&lock);

	if (cmd == PROG_QUERY && (put_user(n, &ua->query.cnt) ||
				  put_user(aflags, &ua->query.aflags)))
		err = -EFAULT;
	list_for_each_entry_safe(at, tmp, &dead, node) {
		obj_put(at->prog);
		iput(at->target);
		kfree(at);
	}
	if (prog)
		obj_put(prog);
	fput(f);
	return err;
}

/* ---------- bpffs ---------- */

static const struct super_operations fs_sops;
static const struct inode_operations fs_dir_iops;

static int deny_open(struct inode *i, struct file *f) { return -EIO; }
static const struct file_operations pin_fops = { .open = deny_open };

static struct inode *fs_inode(struct super_block *sb, const struct inode *dir,
			      umode_t mode)
{
	struct inode *i = new_inode(sb);

	if (!i)
		return NULL;
	i->i_ino = get_next_ino();
	i->i_atime = i->i_mtime = i->i_ctime = CURRENT_TIME;
	inode_init_owner(i, dir, mode);
	if (S_ISDIR(mode)) {
		i->i_op = &fs_dir_iops;
		i->i_fop = &simple_dir_operations;
		inc_nlink(i);
	} else {
		i->i_fop = &pin_fops;
	}
	return i;
}

static int fs_mkdir(struct inode *dir, struct dentry *d, umode_t mode)
{
	struct inode *i = fs_inode(dir->i_sb, dir, mode | S_IFDIR);

	if (!i)
		return -ENOMEM;
	d_instantiate(d, i);
	dget(d);
	inc_nlink(dir);
	return 0;
}

static const struct inode_operations fs_dir_iops = {
	.lookup = simple_lookup,
	.mkdir = fs_mkdir,
	.rmdir = simple_rmdir,
	.unlink = simple_unlink,
#ifdef RENAME_NOREPLACE
	.rename2 = simple_rename,
#else
	.rename = simple_rename,
#endif
};

static void fs_evict(struct inode *i)
{
	truncate_inode_pages(&i->i_data, 0);
#if LINUX_VERSION_CODE < KERNEL_VERSION(3, 5, 0)
	end_writeback(i);
#else
	clear_inode(i);
#endif
	if (i->i_private)
		obj_put(i->i_private);
}

static const struct super_operations fs_sops = {
	.statfs = simple_statfs,
	.drop_inode = generic_delete_inode,
	.evict_inode = fs_evict,
};

static int fs_fill(struct super_block *sb, void *data, int silent)
{
	struct inode *root;

	sb->s_blocksize = PAGE_CACHE_SIZE;
	sb->s_blocksize_bits = PAGE_CACHE_SHIFT;
	sb->s_magic = BPF_FS_MAGIC;
	sb->s_op = &fs_sops;
	sb->s_time_gran = 1;
	root = fs_inode(sb, NULL, S_IFDIR | S_ISVTX | 0777);
	if (!root)
		return -ENOMEM;
	sb->s_root = d_make_root(root);
	return sb->s_root ? 0 : -ENOMEM;
}

static struct dentry *fs_mount(struct file_system_type *t, int flags,
			       const char *dev, void *data)
{
	return mount_nodev(t, flags, data, fs_fill);
}

static struct file_system_type fs_type = {
	.owner = THIS_MODULE,
	.name = "bpf",
	.mount = fs_mount,
	.kill_sb = kill_litter_super,
};

static long obj_pin(union attr *a)
{
	struct obj *o = obj_get_fd(a->pin.fd, -1, 0);
	struct dentry *d;
	struct inode *i;
	struct path dir;
	char *name;
	long err;

	if (IS_ERR(o))
		return PTR_ERR(o);
	name = strndup_user(uptr(a->pin.path), PATH_MAX);
	if (IS_ERR(name)) {
		err = PTR_ERR(name);
		goto out;
	}
	d = kern_path_create(AT_FDCWD, name, &dir, 0);
	kfree(name);
	if (IS_ERR(d)) {
		err = PTR_ERR(d);
		goto out;
	}
	err = -EPERM;
	if (dir.dentry->d_sb->s_magic == BPF_FS_MAGIC) {
		err = -ENOMEM;
		i = fs_inode(dir.dentry->d_sb, dir.dentry->d_inode, S_IFREG | 0600);
		if (i) {
			i->i_private = o;	/* inode takes our reference */
			o = NULL;
			d_instantiate(d, i);
			dget(d);
			err = 0;
		}
	}
#if LINUX_VERSION_CODE < KERNEL_VERSION(3, 6, 0)
	dput(d);
	mutex_unlock(&dir.dentry->d_inode->i_mutex);
	path_put(&dir);
#else
	done_path_create(&dir, d);
#endif
out:
	if (o)
		obj_put(o);
	return err;
}

static long obj_get_path(union attr *a)
{
	int flags = (a->pin.flags & 8) ? O_RDONLY :
		    (a->pin.flags & 16) ? O_WRONLY : O_RDWR;
	int mask = flags == O_RDONLY ? MAY_READ :
		   flags == O_WRONLY ? MAY_WRITE : MAY_READ | MAY_WRITE;
	struct obj *o = NULL;
	struct inode *i;
	struct path p;
	char *name = strndup_user(uptr(a->pin.path), PATH_MAX);
	long err;

	if (IS_ERR(name))
		return PTR_ERR(name);
	err = kern_path(name, LOOKUP_FOLLOW, &p);
	kfree(name);
	if (err)
		return err;
	i = p.dentry->d_inode;
	err = -EACCES;
	if (i->i_sb->s_magic == BPF_FS_MAGIC && S_ISREG(i->i_mode) && i->i_private) {
		err = inode_permission(i, mask);
		if (!err) {
			o = i->i_private;
			atomic_inc(&o->ref);
		}
	}
	path_put(&p);
	return o ? obj_fd(o, flags) : err;
}

/* ---------- syscall ---------- */

SYSCALL_DEFINE3(bpf, int, cmd, void __user *, uattr, unsigned int, size)
{
	union attr __user *ua = uattr;
	union attr a;

	memset(&a, 0, sizeof(a));
	if (copy_from_user(&a, uattr, min_t(u32, size, sizeof(a))))
		return -EFAULT;

	switch (cmd) {	/* guarded by fd mode / file permissions */
	case LOOKUP: case UPDATE: case DELETE: case NEXT_KEY:
		return map_op(cmd, &a);
	case OBJ_GET:
		return obj_get_path(&a);
	case OBJ_INFO:
		return obj_info(&a, ua);
	}

	if (!capable(CAP_SYS_ADMIN) && !capable(CAP_NET_ADMIN))
		return -EPERM;

	switch (cmd) {
	case MAP_CREATE:
		return map_create(&a);
	case PROG_LOAD:
		return prog_load(&a);
	case OBJ_PIN:
		return obj_pin(&a);
	case PROG_ATTACH: case PROG_DETACH: case PROG_QUERY:
		return attach_op(cmd, &a, ua);
	case PROG_NEXT_ID: case MAP_NEXT_ID: case PROG_BY_ID: case MAP_BY_ID:
		return by_id(cmd, &a, ua);
	case MAP_FREEZE: {
		struct obj *o = obj_get_fd(a.elem.fd, O_MAP, FMODE_WRITE);

		if (IS_ERR(o))
			return PTR_ERR(o);
		o->frozen = true;
		obj_put(o);
		return 0;
	}
	case BTF_LOAD: case RAW_TP_OPEN: case LINK_CREATE: case ENABLE_STATS:
		return misc_fd();
	case LINK_UPDATE: case PROG_BIND_MAP:
		return 0;
	}
	return -EINVAL;
}

static int __init nullbpf_init(void)
{
	struct kobject *mnt = kobject_create_and_add("bpf", fs_kobj);
	int err;

	if (!mnt)
		return -ENOMEM;
	err = register_filesystem(&fs_type);
	if (err)
		kobject_put(mnt);
	return err;
}
fs_initcall(nullbpf_init);

/* ---------- xt_bpf revision 1 (-m bpf --object-pinned) ---------- */

#ifdef CONFIG_NETFILTER_XTABLES
#include <linux/netfilter/x_tables.h>

struct nullbpf_xt_info {		/* layout of struct xt_bpf_info_v1 */
	u16 mode, num_elem;
	s32 fd;
	char path[512];
	void *filter __aligned(8);
};

/* programs never run, so the rule never matches */
static bool nullbpf_xt_match(const struct sk_buff *skb, struct xt_action_param *par)
{
	return false;
}

static int nullbpf_xt_check(const struct xt_mtchk_param *par)
{
	return 0;
}

static struct xt_match nullbpf_xt __read_mostly = {
	.name = "bpf",
	.revision = 1,
	.family = NFPROTO_UNSPEC,
	.match = nullbpf_xt_match,
	.checkentry = nullbpf_xt_check,
	.matchsize = XT_ALIGN(sizeof(struct nullbpf_xt_info)),
	.me = THIS_MODULE,
};

static int __init nullbpf_xt_init(void)
{
	return xt_register_match(&nullbpf_xt);
}
late_initcall(nullbpf_xt_init);	/* must run after x_tables init */
#endif
