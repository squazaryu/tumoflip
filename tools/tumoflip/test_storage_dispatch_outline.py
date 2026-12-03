"""Keep synchronous Storage request/lock semantics while outlining marshalling."""
from pathlib import Path
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

SOURCE = Path(__file__).resolve().parents[2] / 'applications/services/storage/storage_external_api.c'


def fixture():
    source = SOURCE.read_text()
    start = '#define S_API_PROLOGUE' if '#define S_API_PROLOGUE' in source else '#define S_FILE_API_PROLOGUE'
    prefix = source[source.index(start):source.index('typedef enum {')]
    helper = ''
    for signature in ('static SAReturn storage_api_call(', 'static void storage_api_call(',
                      'static void\n    storage_api_call('):
        if signature in source:
            helper = function(source, signature)
    return r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
#define UNUSED(x) ((void)(x))
enum {FSE_OK=0,StorageCommandFileRead,StorageCommandCommonFSInfo,StorageCommandSDStatus,
      StorageCommandFileSize,StorageCommandFileSync,StorageCommandCommonResolvePath,
      FuriStatusOk=0,FuriWaitForever=0xffffffffu};
typedef int FS_Error,StorageCommand;
typedef struct{bool ready,freed;}Lock;
typedef Lock*FuriApiLock;
typedef struct{void*message_queue;}Storage;
typedef struct{Storage*storage;}File;
typedef struct{unsigned value;}FuriString;
typedef union{
    struct{File*file;void*buff;uint16_t bytes_to_read;}fread;
    struct{const char*fs_path;uint64_t*total_space,*free_space;unsigned thread_id;}cfsinfo;
    struct{File*file;}file;
    struct{FuriString*path;unsigned thread_id;}cresolvepath;
}SAData;
typedef union{bool bool_value;uint16_t uint16_value;uint64_t uint64_value;FS_Error error_value;const char*cstring_value;}SAReturn;
typedef struct{FuriApiLock lock;StorageCommand command;SAData*data;SAReturn*return_data;}StorageMessage;
static Lock locks[8];static unsigned allocated,queued,waited,freed;
static bool queue_fails;static int fs_error;static jmp_buf crash;
static bool bool_reply=true;
#define furi_check(c) do{if(!(c))longjmp(crash,1);}while(0)
static FuriApiLock api_lock_alloc_locked(void){assert(allocated<8);return &locks[allocated++];}
static void api_lock_wait_unlock_and_free(FuriApiLock l){assert(l->ready&&!l->freed);waited++;l->freed=true;freed++;}
static unsigned furi_thread_get_current_id(void){return 0x1234;}
static int furi_message_queue_put(void*q,const StorageMessage*m,unsigned timeout){
    assert(q==locks&&timeout==FuriWaitForever&&m&&m->data&&m->return_data&&m->lock);
    assert(!m->lock->ready&&!m->lock->freed);queued++;
    if(queue_fails)return -1;
    switch(m->command){
    case StorageCommandFileRead:
        assert(m->data->fread.file&&m->data->fread.bytes_to_read==3);
        memcpy(m->data->fread.buff,"abc",3);m->return_data->uint16_value=3;break;
    case StorageCommandCommonFSInfo:
        assert(!strcmp(m->data->cfsinfo.fs_path,"/ext")&&m->data->cfsinfo.thread_id==0x1234);
        if(!fs_error){*m->data->cfsinfo.total_space=UINT64_C(1)<<40;*m->data->cfsinfo.free_space=UINT64_C(1)<<39;}
        m->return_data->error_value=fs_error;break;
    case StorageCommandSDStatus:m->return_data->error_value=7;break;
    case StorageCommandFileSize:m->return_data->uint64_value=UINT64_C(0xfedcba9876543210);break;
    case StorageCommandFileSync:m->return_data->bool_value=bool_reply;break;
    case StorageCommandCommonResolvePath:
        assert(m->data->cresolvepath.path->value==19&&m->data->cresolvepath.thread_id==0x1234);
        break; /* Void command intentionally writes no return union member. */
    default:assert(false);
    }
    m->lock->ready=true;return FuriStatusOk;
}
''' + helper + '\n' + prefix + '\n' + '\n'.join(function(source, s) for s in (
        'static FS_Error storage_sd_command(', 'static bool storage_file_command_bool(',
        'static uint64_t storage_file_command_uint64(', 'static uint16_t storage_file_read_underlying(',
        'FS_Error storage_common_fs_info(', 'FS_Error storage_sd_status(',
        'void storage_common_resolve_path_and_ensure_app_directory(',
    ))


class StorageDispatchOutlineTests(unittest.TestCase):
    def test_command_arguments_results_and_exactly_one_lock_lifecycle(self):
        native(fixture() + r'''
int main(void){
    Storage s={.message_queue=locks};File f={.storage=&s};uint64_t total=0,available=0;char out[4]={0};
    assert(!storage_file_read_underlying(NULL,NULL,0)&&!allocated);
    assert(storage_file_read_underlying(&f,out,3)==3&&!strcmp(out,"abc"));
    assert(storage_common_fs_info(&s,"/ext",&total,&available)==FSE_OK);
    assert(total==(UINT64_C(1)<<40)&&available==(UINT64_C(1)<<39));
    fs_error=5;assert(storage_common_fs_info(&s,"/ext",&total,&available)==5);
    assert(total==(UINT64_C(1)<<40)&&available==(UINT64_C(1)<<39));
    assert(storage_sd_status(&s)==7);
    assert(storage_file_command_uint64(&f,StorageCommandFileSize)==UINT64_C(0xfedcba9876543210));
    assert(storage_file_command_bool(&f,StorageCommandFileSync));bool_reply=false;
    assert(!storage_file_command_bool(&f,StorageCommandFileSync));
    FuriString path={.value=19};storage_common_resolve_path_and_ensure_app_directory(&s,&path);
    assert(allocated==8&&queued==8&&waited==8&&freed==8);return 0;
}
''')

    def test_queue_failure_still_panics_without_waiting_on_a_never_sent_request(self):
        native(fixture() + r'''
int main(void){
    (void)storage_file_read_underlying;(void)storage_common_fs_info;
    (void)storage_file_command_bool;(void)storage_file_command_uint64;
    (void)storage_common_resolve_path_and_ensure_app_directory;
    Storage s={.message_queue=locks};queue_fails=true;
    if(!setjmp(crash)){(void)storage_sd_status(&s);assert(!"queue failure must not become success");}
    assert(allocated==1&&queued==1&&!waited&&!freed);return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
