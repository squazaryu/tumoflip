"""Compile actual allocation wrappers against deterministic host heap substitutes."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


class AllocationBounds(unittest.TestCase):
    def test_real_heap_header_size_helper(self):
        source = (ROOT / 'furi/core/memmgr_heap.c').read_text()
        helper = function(source, 'size_t memmgr_heap_get_block_size(')
        harness = r'''
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
typedef struct BlockLink { struct BlockLink* pxNextFreeBlock; size_t xBlockSize; } BlockLink_t;
static const size_t xHeapStructSize=sizeof(BlockLink_t);
#define heapBLOCK_ALLOCATED_BITMASK ((size_t)1 << (sizeof(size_t)*8-1))
#define heapBLOCK_IS_ALLOCATED(p) ((p)->xBlockSize & heapBLOCK_ALLOCATED_BITMASK)
#define heapPROTECT_BLOCK_POINTER(p) (p)
#define heapSUBTRACT_WILL_UNDERFLOW(a,b) ((a)<(b))
#define heapVALIDATE_BLOCK_POINTER(p) ((void)(p))
#define configASSERT(p) ((void)0)
''' + helper + r'''
int main(void) {
    struct { BlockLink_t header; unsigned char data[16]; } block;
    block.header.pxNextFreeBlock=NULL;
    block.header.xBlockSize=(sizeof(BlockLink_t)+16)|heapBLOCK_ALLOCATED_BITMASK;
    assert(memmgr_heap_get_block_size(NULL)==0);
    assert(memmgr_heap_get_block_size(block.data)==16);
    block.header.xBlockSize=sizeof(BlockLink_t)+16;
    assert(memmgr_heap_get_block_size(block.data)==0);
    block.header.xBlockSize=heapBLOCK_ALLOCATED_BITMASK|1;
    assert(memmgr_heap_get_block_size(block.data)==0);
    block.header.xBlockSize=(sizeof(BlockLink_t)+16)|heapBLOCK_ALLOCATED_BITMASK;
    block.header.pxNextFreeBlock=&block.header;
    assert(memmgr_heap_get_block_size(block.data)==0);
}
'''
        with tempfile.TemporaryDirectory(prefix='tumo-heap-header-') as folder:
            work = Path(folder)
            (work / 'test.c').write_text(harness)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            str(work / 'test.c'), '-o', str(work / 'test')], check=True)
            subprocess.run([str(work / 'test')], check=True)

    def test_real_wrappers(self):
        source = (ROOT / 'furi/core/memmgr.c').read_text()
        wrappers = '\n'.join(function(source, signature) for signature in [
            'void* realloc(', 'void* calloc('])
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
static unsigned char old[8], fresh[32];
static size_t requested, freed;
static jmp_buf failure;
static void* pvPortMalloc(size_t n) { requested=n; memset(fresh,0,sizeof fresh); return fresh; }
static void vPortFree(void* p) { if(p) freed++; }
size_t memmgr_heap_get_block_size(const void* p) { assert(p==old); return sizeof old; }
static void* checked_copy(void* d,const void* s,size_t n) {
    assert(n<=sizeof old); return memcpy(d,s,n);
}
#undef memcpy
#define memcpy checked_copy
#define furi_check(ok, ...) do { if(!(ok)) longjmp(failure,1); } while(0)
#define realloc test_realloc
#define calloc test_calloc
''' + wrappers + r'''
int main(void) {
    memset(old,42,sizeof old);
    assert(test_realloc(old,16)==fresh);
    for(size_t i=0;i<16;i++) assert(fresh[i]==(i<8 ? 42 : 0));
    assert(freed==1);
    assert(test_realloc(old,4)==fresh && fresh[3]==42 && fresh[4]==0);
    assert(test_realloc(NULL,12)==fresh && requested==12);
    assert(test_realloc(old,0)==NULL);
    assert(test_calloc(3,4)==fresh && requested==12);
    assert(test_calloc(0,4)==fresh && requested==0);
    requested=123;
    if(setjmp(failure)==0) { test_calloc(SIZE_MAX,2); assert(!"overflow accepted"); }
    assert(requested==123);
    if(setjmp(failure)==0) { test_calloc(SIZE_MAX/4+1,4); assert(!"overflow accepted"); }
    assert(requested==123);
}
'''
        with tempfile.TemporaryDirectory(prefix='tumo-allocator-') as folder:
            work = Path(folder)
            (work / 'test.c').write_text(harness)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            str(work / 'test.c'), '-o', str(work / 'test')], check=True)
            subprocess.run([str(work / 'test')], check=True)


if __name__ == '__main__':
    unittest.main()
