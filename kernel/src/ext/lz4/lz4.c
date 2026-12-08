#include <stdbool.h>
#include <stdint.h>
#include <limits.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <core/version.h>
#include <core/cmd.h>
#include <core/ext.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/dev/vfs.h>
#include <core/arch/heap.h>
#include <core/services/logger.h>
#include <lz4.h>

/* codebase: 0.2.0 */

/* LZ4 compression algorithm library v1.11.1
 *
 * repo: https://github.com/lz4/lz4
 *
 */


/* helpers */

static void *read_whole_file(const char *path, size_t *out_size)
{
    struct vfs_file *f = vfs_open(path, VFS_O_RDONLY);
    if (!f)
        return NULL;

    struct vfs_stat st;
    if (vfs_stat(path, &st) != 0 || st.type != VFS_FILE) {
        vfs_close(f);
        return NULL;
    }
    if (st.size == 0 || st.size > (uint64_t)INT_MAX) {
        vfs_close(f);
        return NULL;
    }

    void *buf = kmalloc((size_t)st.size);
    if (!buf) {
        vfs_close(f);
        return NULL;
    }

    size_t got = 0;
    while (got < (size_t)st.size) {
        long n = vfs_read(f, (uint8_t *)buf + got, (size_t)st.size - got);
        if (n <= 0) {
            kfree(buf);
            vfs_close(f);
            return NULL;
        }
        got += (size_t)n;
    }
    vfs_close(f);

    *out_size = got;
    return buf;
}

static bool write_whole_file(const char *path, const void *data, size_t size)
{
    struct vfs_file *f = vfs_open(path, VFS_O_WRONLY | VFS_O_CREAT | VFS_O_TRUNC);
    if (!f)
        return false;

    size_t put = 0;
    while (put < size) {
        long n = vfs_write(f, (const uint8_t *)data + put, size - put);
        if (n <= 0) {
            vfs_close(f);
            return false;
        }
        put += (size_t)n;
    }
    vfs_close(f);
    return true;
}

/* compress  */

static int cmd_lz4_compress_fn(const struct cmd_args *a)
{
    if (a->argc != 2) {
        kprintf("usage: compress <src> <dst>\n");
        return -1;
    }
    const char *src = a->argv[0];
    const char *dst = a->argv[1];

    size_t src_size = 0;
    void *src_buf = read_whole_file(src, &src_size);
    if (!src_buf) {
        kprintf("compress: cannot read '%s'\n", src);
        return -1;
    }

    int bound = LZ4_compressBound((int)src_size);
    if (bound <= 0) {
        kprintf("compress: input too large (%zu bytes)\n", src_size);
        kfree(src_buf);
        return -1;
    }

    /* 4-byte LE header carrying the original size, so decompress does not need a side-channel. Not the LZ4 frame format. */
    char *dst_buf = kmalloc(sizeof(uint32_t) + (size_t)bound);
    if (!dst_buf) {
        kprintf("compress: out of memory\n");
        kfree(src_buf);
        return -1;
    }

    uint32_t orig = (uint32_t)src_size;
    dst_buf[0] = (char)((orig >>  0) & 0xff);
    dst_buf[1] = (char)((orig >>  8) & 0xff);
    dst_buf[2] = (char)((orig >> 16) & 0xff);
    dst_buf[3] = (char)((orig >> 24) & 0xff);

    int n = LZ4_compress_default((const char *)src_buf,
                                 dst_buf + sizeof(uint32_t),
                                 (int)src_size,
                                 bound);
    if (n <= 0) {
        kprintf("compress: LZ4 returned %d\n", n);
        kfree(dst_buf);
        kfree(src_buf);
        return -1;
    }

    size_t total = sizeof(uint32_t) + (size_t)n;
    bool ok = write_whole_file(dst, dst_buf, total);

    kfree(dst_buf);
    kfree(src_buf);

    if (!ok) {
        kprintf("compress: cannot write '%s'\n", dst);
        return -1;
    }

    kprintf("compress: %zu -> %zu bytes, wrote '%s'\n", src_size, total, dst);
    return CMD_OK;
}

/* decompress - */

static int cmd_lz4_decompress_fn(const struct cmd_args *a)
{
    if (a->argc != 2) {
        kprintf("usage: decompress <src> <dst>\n");
        return -1;
    }
    const char *src = a->argv[0];
    const char *dst = a->argv[1];

    size_t src_size = 0;
    void *src_buf = read_whole_file(src, &src_size);
    if (!src_buf) {
        kprintf("decompress: cannot read '%s'\n", src);
        return -1;
    }

    if (src_size < sizeof(uint32_t)) {
        kprintf("decompress: '%s' too short\n", src);
        kfree(src_buf);
        return -1;
    }

    const uint8_t *h = src_buf;
    uint32_t orig = (uint32_t)h[0]
                  | ((uint32_t)h[1] <<  8)
                  | ((uint32_t)h[2] << 16)
                  | ((uint32_t)h[3] << 24);

    if (orig == 0 || orig > (uint32_t)INT_MAX) {
        kprintf("decompress: bad header size %u\n", orig);
        kfree(src_buf);
        return -1;
    }

    char *out_buf = kmalloc(orig);
    if (!out_buf) {
        kprintf("decompress: out of memory (need %u bytes)\n", orig);
        kfree(src_buf);
        return -1;
    }

    int n = LZ4_decompress_safe((const char *)src_buf + sizeof(uint32_t),
                                out_buf,
                                (int)(src_size - sizeof(uint32_t)),
                                (int)orig);
    if (n < 0) {
        kprintf("decompress: LZ4 rejected input (%d)\n", n);
        kfree(out_buf);
        kfree(src_buf);
        return -1;
    }
    if ((uint32_t)n != orig) {
        kprintf("decompress: size mismatch (header=%u got=%d)\n", orig, n);
        kfree(out_buf);
        kfree(src_buf);
        return -1;
    }

    bool ok = write_whole_file(dst, out_buf, (size_t)n);

    kfree(out_buf);
    kfree(src_buf);

    if (!ok) {
        kprintf("decompress: cannot write '%s'\n", dst);
        return -1;
    }

    kprintf("decompress: %zu -> %u bytes, wrote '%s'\n", src_size, orig, dst);
    return CMD_OK;
}

SYM_COMMAND(zip, "[a:str] [b:str]", "LZ4-compressor", cmd_lz4_compress_fn);
SYM_COMMAND(unzip, "[a:str] [b:str]", "LZ4-decompressor", cmd_lz4_decompress_fn);

/* extension greeter */
static int lz4_init(void) {
    log_write("    lz4_init()\n");
    return 0;
}
SYM_EXTENSION(lz4, lz4_init, EXT_PRIO_APPLET);
