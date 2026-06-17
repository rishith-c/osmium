#include "storage.h"
#include "vfs.h"
#include "mem.h"

/*
 * Serialize the VFS tree to a flat blob and back. Format:
 *   u32 count
 *   count x entry:  u8 is_dir, u16 pathlen, path[pathlen], u32 clen, content[clen]
 * Paths are absolute ("/home/user/notes/scratch.txt"). The block layer
 * (storage_write_blob/read_blob) stores the blob on disk / in a host file.
 */
#define FS_CAP (256 * 1024)

static void put_u32(uint8_t *b, int off, uint32_t v) {
    b[off] = v & 0xFF; b[off+1] = (v>>8)&0xFF; b[off+2] = (v>>16)&0xFF; b[off+3] = (v>>24)&0xFF;
}
static uint32_t get_u32(const uint8_t *b, int off) {
    return (uint32_t)b[off] | ((uint32_t)b[off+1]<<8) | ((uint32_t)b[off+2]<<16) | ((uint32_t)b[off+3]<<24);
}

static void emit(uint8_t *buf, int cap, int *off, int *count,
                 bool is_dir, const char *path, const char *content) {
    int pl = (int)kstrlen(path);
    int cl = content ? (int)kstrlen(content) : 0;
    if (*off + 1 + 2 + pl + 4 + cl > cap) return;   /* out of room: skip */
    buf[(*off)++] = is_dir ? 1 : 0;
    buf[(*off)++] = (uint8_t)((pl >> 8) & 0xFF);
    buf[(*off)++] = (uint8_t)(pl & 0xFF);
    for (int i = 0; i < pl; i++) buf[(*off)++] = (uint8_t)path[i];
    put_u32(buf, *off, (uint32_t)cl); *off += 4;
    for (int i = 0; i < cl; i++) buf[(*off)++] = (uint8_t)content[i];
    (*count)++;
}

static void walk(uint8_t *buf, int cap, int *off, int *count, vnode_t *node, const char *path) {
    for (int i = 0; i < node->child_count; i++) {
        vnode_t *c = node->children[i];
        char cp[256];
        int n = 0;
        for (int k = 0; path[k] && n < 254; k++) cp[n++] = path[k];
        if (n < 254) cp[n++] = '/';
        for (int k = 0; c->name[k] && n < 255; k++) cp[n++] = c->name[k];
        cp[n] = 0;
        emit(buf, cap, off, count, c->is_dir, cp, c->content);
        if (c->is_dir) walk(buf, cap, off, count, c, cp);
    }
}

static int vfs_serialize(uint8_t *buf, int cap) {
    if (cap < 4) return 0;
    int off = 4, count = 0;
    walk(buf, cap, &off, &count, vfs_root(), "");
    put_u32(buf, 0, (uint32_t)count);
    return off;
}

/* create (or fetch) the node named by an absolute path */
static vnode_t *create_path(const char *path, bool is_dir) {
    vnode_t *cur = vfs_root();
    const char *p = path;
    if (*p == '/') p++;
    char comp[VFS_NAME_MAX];
    while (*p) {
        int n = 0;
        while (*p && *p != '/' && n < VFS_NAME_MAX - 1) comp[n++] = *p++;
        comp[n] = 0;
        bool last = (*p == 0);
        if (*p == '/') p++;
        if (last && !is_dir) return vfs_create(cur, comp);
        cur = vfs_mkdir(cur, comp);
        if (!cur) return NULL;
    }
    return cur;
}

static void vfs_deserialize(const uint8_t *buf, int len) {
    if (len < 4) return;
    uint32_t count = get_u32(buf, 0);
    int off = 4;
    for (uint32_t e = 0; e < count && off < len; e++) {
        bool is_dir = buf[off++] != 0;
        int pl = (buf[off] << 8) | buf[off+1]; off += 2;
        char path[256];
        int cpl = pl > 255 ? 255 : pl;
        for (int i = 0; i < cpl; i++) path[i] = (char)buf[off + i];
        path[cpl] = 0;
        off += pl;
        int cl = (int)get_u32(buf, off); off += 4;
        const char *content = (const char *)(buf + off);
        off += cl;
        if (off > len) break;
        if (is_dir) {
            create_path(path, true);
        } else {
            vnode_t *f = create_path(path, false);
            if (f) {
                char *tmp = (char *)kmalloc(cl + 1);
                for (int i = 0; i < cl; i++) tmp[i] = content[i];
                tmp[cl] = 0;
                vfs_set_content(f, tmp);
                kfree(tmp);
            }
        }
    }
}

void storage_save_vfs(void) {
    uint8_t *buf = (uint8_t *)kmalloc(FS_CAP);
    if (!buf) return;
    int len = vfs_serialize(buf, FS_CAP);
    if (len > 0) storage_write_blob(buf, len);
    kfree(buf);
}

void storage_load_vfs(void) {
    uint8_t *buf = (uint8_t *)kmalloc(FS_CAP);
    if (!buf) return;
    int len = storage_read_blob(buf, FS_CAP);
    if (len > 0) vfs_deserialize(buf, len);
    kfree(buf);
}
