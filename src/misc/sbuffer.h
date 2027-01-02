#ifndef SBUFFER_H
#define SBUFFER_H

struct buf_hdr
{
    int len;
    int cap;
    char buf[0];
};

#define buf__hdr(b) ((struct buf_hdr *)((char *)(b) - offsetof(struct buf_hdr, buf)))
#define buf__should_grow(b, n) (buf_len(b) + (n) > buf_cap(b))
#define buf__fit(b, n) (buf__should_grow(b, n) ? ((b) = buf__grow_f(b, buf_len(b) + (n), sizeof(*(b)))) : 0)

#define buf_len(b) ((b) ? buf__hdr(b)->len : 0)
#define buf_cap(b) ((b) ? buf__hdr(b)->cap : 0)
#define buf_last(b) ((b)[buf_len(b)-1])
#define buf_push(b, x) (buf__fit(b, 1), (b)[buf_len(b)] = (x), buf__hdr(b)->len++)
#define buf_del(b, x) ((b) ? (b)[x] = (b)[buf_len(b)-1], buf__hdr(b)->len-- : 0)
//
// NOTE: buf_del moves the last element into the hole. buf_del_ordered keeps the
// order of the remaining elements, for buffers where that order means something.
//
#define buf_del_ordered(b, x) ((b) ? memmove((b)+(x), (b)+(x)+1, sizeof(*(b))*(buf_len(b)-(x)-1)), buf__hdr(b)->len-- : 0)
#define buf_free(b) ((b) ? free(buf__hdr(b)) : 0)

static void *buf__grow_f(const void *buf, int new_len, int elem_size)
{
    int new_cap = max(1 + 2*buf_cap(buf), new_len);
    int new_size = offsetof(struct buf_hdr, buf) + new_cap*elem_size;
    struct buf_hdr *new_hdr = realloc(buf ? buf__hdr(buf) : 0, new_size);
    new_hdr->cap = new_cap;
    if (!buf) {
        new_hdr->len = 0;
    }
    return new_hdr->buf;
}

struct ts_buf_hdr
{
    int len;
    int cap;
    char buf[0];
};

#define ts_buf__hdr(b) ((struct ts_buf_hdr *)((char *)(b) - offsetof(struct ts_buf_hdr, buf)))
#define ts_buf__should_grow(b, n) (ts_buf_len(b) + (n) > ts_buf_cap(b))
#define ts_buf__fit(b, n) (ts_buf__should_grow(b, n) ? ((b) = ts_buf__grow_f(b, ts_buf_len(b) + (n), sizeof(*(b)))) : 0)

#define ts_buf_len(b) ((b) ? ts_buf__hdr(b)->len : 0)
#define ts_buf_cap(b) ((b) ? ts_buf__hdr(b)->cap : 0)
#define ts_buf_last(b) ((b)[ts_buf_len(b)-1])
#define ts_buf_push(b, x) (ts_buf__fit(b, 1), (b)[ts_buf_len(b)] = (x), ts_buf__hdr(b)->len++)
#define ts_buf_del(b, x) ((b) ? (b)[x] = (b)[ts_buf_len(b)-1], ts_buf__hdr(b)->len-- : 0)

static void *ts_buf__grow_f(const void *buf, int new_len, int elem_size)
{
    struct ts_buf_hdr *new_hdr;
    int new_cap = max(1 + 2*ts_buf_cap(buf), new_len);
    int new_size = offsetof(struct ts_buf_hdr, buf) + new_cap*elem_size;

    if (buf) {
        //
        // NOTE: The buffer is grown in place, so it must be the most recent
        // allocation in temporary storage. ts_expand asserts exactly that,
        // reserves only the delta and checks the arena bounds.
        //
        int old_size = offsetof(struct ts_buf_hdr, buf) + ts_buf_cap(buf)*elem_size;
        new_hdr = ts_expand(ts_buf__hdr(buf), old_size, new_size - old_size);
    } else {
        new_hdr = ts_alloc_aligned(8, new_size);
    }

    new_hdr->cap = new_cap;
    if (!buf) {
        new_hdr->len = 0;
    }
    return new_hdr->buf;
}

#endif
