#include "vfs.h"
#include "mem.h"

static vnode_t *g_root;
static bool     g_ready;

static vnode_t *mk(const char *name, bool is_dir, const char *content,
                   vnode_t *parent) {
    vnode_t *n = (vnode_t *)kmalloc(sizeof(vnode_t));
    kmemset(n, 0, sizeof(*n));
    int i = 0;
    for (; name[i] && i < VFS_NAME_MAX - 1; i++) n->name[i] = name[i];
    n->name[i] = 0;
    n->is_dir = is_dir;
    n->content = content;
    n->parent = parent;
    if (parent && parent->child_count < VFS_MAX_CHILDREN)
        parent->children[parent->child_count++] = n;
    return n;
}

void vfs_init(void) {
    if (g_ready) return;
    g_ready = true;

    g_root = mk("", true, NULL, NULL);

    vnode_t *home = mk("home", true, NULL, g_root);
    vnode_t *user = mk("user", true, NULL, home);
    mk("readme.txt", false,
       "Welcome to Osmium OS!\n\n"
       "This is a small but real operating system:\n"
       " - boots via Limine into 64-bit long mode\n"
       " - software-rendered desktop + window manager\n"
       " - PS/2 keyboard and mouse drivers\n"
       " - a terminal running a spinning ASCII donut\n\n"
       "Try the Terminal app and type 'help'.\n", user);
    mk("notes.txt", false,
       "TODO\n----\n[x] framebuffer graphics\n[x] compositor\n"
       "[x] the donut\n[ ] preemptive scheduler\n[ ] real filesystem\n", user);
    mk("hello.c", false,
       "#include <stdio.h>\n\nint main(void) {\n"
       "    puts(\"hello from osmium\");\n    return 0;\n}\n", user);

    vnode_t *etc = mk("etc", true, NULL, g_root);
    mk("motd", false, "Osmium OS - have fun hacking on the kernel.\n", etc);
    mk("hostname", false, "osmium\n", etc);

    vnode_t *apps = mk("apps", true, NULL, g_root);
    mk("terminal", false, "the donut terminal (binary)\n", apps);
    mk("files", false, "this file manager (binary)\n", apps);
    mk("settings", false, "desktop settings (binary)\n", apps);

    mk("about.txt", false,
       "Osmium OS " OS_VERSION "\nA hobby OS prototype.\n", g_root);
}

vnode_t *vfs_root(void) { return g_root; }

int vfs_file_size(const vnode_t *n) {
    if (!n || n->is_dir || !n->content) return 0;
    return (int)kstrlen(n->content);
}
