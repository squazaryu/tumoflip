"""Case-only rename and copy failure checks; simulated SD, no real file mutation."""
from pathlib import Path
import re
import unittest
from tools.tumoflip.test_hotplug_assets import function
from tools.tumoflip.test_nfc_completion_equality import native
ROOT=Path(__file__).resolve().parents[2]
STORAGE=ROOT/'applications/services/storage/storage_external_api.c'


class RenameSafetyTests(unittest.TestCase):
    def test_failed_archive_rename_does_not_move_its_favorite(self):
        actual=function((ROOT/'applications/main/archive/helpers/archive_files.c').read_text(),
                        'FS_Error archive_rename_copy_file_or_dir(')
        native(r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#define furi_assert assert
#define FURI_LOG_I(...) ((void)0)
#define FURI_LOG_E(...) ((void)0)
#define RECORD_STORAGE "storage"
#define MAX_EXT_LEN 6
enum {FSE_OK,FSE_EXIST,FSE_INVALID_NAME,FSE_INTERNAL};typedef int FS_Error;typedef int Storage;
typedef struct {char data[256];} FuriString;
static unsigned favorites;static FS_Error outcome=FSE_INTERNAL;
static Storage* furi_record_open(const char* n){(void)n;static Storage s;return &s;}
static void furi_record_close(const char* n){(void)n;}
static FuriString* furi_string_alloc(void){return calloc(1,sizeof(FuriString));}
static FuriString* furi_string_alloc_set(const char* p){FuriString* s=furi_string_alloc();snprintf(s->data,256,"%s",p);return s;}
static void furi_string_free(FuriString* s){free(s);}
static const char* furi_string_get_cstr(FuriString* s){return s->data;}
static void furi_string_cat_printf(FuriString* s,const char* f,...){(void)s;(void)f;}
static bool path_contains_only_ascii(const char* p){(void)p;return true;}
static void path_extract_filename(FuriString* p,FuriString* n,bool b){(void)p;(void)n;(void)b;}
static void path_extract_extension(FuriString* p,char* e,size_t n){(void)p;(void)e;(void)n;}
static void path_extract_dirname(const char* p,FuriString* n){(void)p;(void)n;}
static bool storage_common_equivalent_path(Storage* s,const char* a,const char* b){(void)s;return !strcasecmp(a,b);}
static bool storage_common_exists(Storage* s,const char* p){(void)s;(void)p;return false;}
static FS_Error storage_common_copy(Storage* s,const char* a,const char* b){(void)s;(void)a;(void)b;return outcome;}
static FS_Error storage_common_rename(Storage* s,const char* a,const char* b){return storage_common_copy(s,a,b);}
static void storage_get_next_filename(Storage* s,const char* d,const char* n,const char* e,FuriString* out,unsigned max){(void)s;(void)d;(void)n;(void)e;(void)out;(void)max;}
static bool archive_is_favorite(const char* f,...){(void)f;return true;}
static bool archive_favorites_rename(const char* a,const char* b){(void)a;(void)b;favorites++;return true;}
''' + actual + r'''
int main(void){int context=0;
 assert(archive_rename_copy_file_or_dir(&context,"/ext/old.sub","/ext/new.sub",false)!=FSE_OK && !favorites);
 outcome=FSE_OK;assert(archive_rename_copy_file_or_dir(&context,"/ext/old.sub","/ext/new.sub",false)==FSE_OK && favorites==1);
 assert(archive_rename_copy_file_or_dir(&context,"/ext/old.sub","/ext/copy.sub",true)==FSE_OK && favorites==1);return 0;}
''')

    def test_rename_uses_filesystem_rename_without_copy(self):
        source = STORAGE.read_text()
        actual = function(source, 'FS_Error storage_common_rename(')
        self.assertIn(
            'storage_two_path_command(storage, old_path, new_path, false, StorageCommandCommonRename)',
            actual,
        )
        self.assertNotIn('storage_common_copy', actual)
        self.assertNotIn('storage_simply_remove_recursive', actual)
        native(r"""
#include <assert.h>
#include <stdbool.h>
enum {FSE_OK};
typedef int FS_Error;typedef int Storage;
typedef struct {FS_Error error_value;} SAReturn;
enum {StorageCommandCommonRename=7};
static int calls;
static SAReturn storage_two_path_command(Storage* s,const char* a,const char* b,bool sub,int cmd){
 (void)s;(void)a;(void)b;(void)sub;assert(cmd==StorageCommandCommonRename);calls++;return (SAReturn){FSE_OK};
}
""" + actual + r"""
int main(void){Storage s=0;assert(storage_common_rename(&s,"a","b")==FSE_OK && calls==1);return 0;}
""")

    def test_copy_helper_requires_full_copy_and_close(self):
        source = STORAGE.read_text()
        actual = function(source, 'static FS_Error storage_copy_file(')
        self.assertIn('size > SIZE_MAX', actual)
        self.assertIn('storage_file_copy_to_file(source, destination, size)', actual)
        self.assertIn('storage_file_close(destination)', actual)
        self.assertIn('storage_common_remove(storage, new_path)', actual)
        native(r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
enum {FSE_OK,FSE_DENIED};enum {FSAM_READ,FSAM_WRITE,FSOM_OPEN_EXISTING,FSOM_CREATE_NEW};
typedef int FS_Error;typedef int Storage;typedef struct {int dummy;} File;
static bool copy_ok=true;static bool close_ok=true;static int removed;
static File* storage_file_alloc(Storage* s){(void)s;return (File*)malloc(sizeof(File));}
static bool storage_file_open(File* f,const char* p,int a,int m){(void)f;(void)p;(void)a;(void)m;return true;}
static FS_Error storage_file_get_error(File* f){(void)f;return close_ok?FSE_OK:FSE_DENIED;}
static uint64_t storage_file_size(File* f){(void)f;return 3;}
static bool storage_file_copy_to_file(File* a,File* b,uint64_t n){(void)a;(void)b;(void)n;return copy_ok;}
static bool storage_file_close(File* f){(void)f;return close_ok;}
static void storage_file_free(File* f){free(f);}
static FS_Error storage_common_remove(Storage* s,const char* p){(void)s;(void)p;removed++;return FSE_OK;}
""" + actual + r"""
int main(void){Storage s=0;
 copy_ok=true;close_ok=true;removed=0;assert(storage_copy_file(&s,"a","b")==FSE_OK && removed==0);
 copy_ok=false;close_ok=true;removed=0;assert(storage_copy_file(&s,"a","b")==FSE_DENIED && removed==1);
 copy_ok=true;close_ok=false;removed=0;assert(storage_copy_file(&s,"a","b")==FSE_DENIED && removed==1);
 return 0;}
""")

    def test_validator_allows_case_change_and_initializes_optional_name(self):
        source=(ROOT/'applications/services/gui/modules/validators.c').read_text()
        struct=re.search(r'struct ValidatorIsFile \{.*?\n\};',source,re.S).group()
        actual='\n'.join(function(source,s) for s in ('bool validator_is_file_callback(',
             'ValidatorIsFile* validator_is_file_alloc_init(', 'void validator_is_file_free('))
        native(r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define furi_check assert
#define RECORD_STORAGE "storage"
enum {FSE_OK,FSE_NOT_EXIST};typedef int Storage;
typedef struct {char data[256];} FuriString;typedef struct ValidatorIsFile ValidatorIsFile;
static void* poison_alloc(size_t n){void* p=malloc(n);memset(p,0xA5,n);return p;}
static char* own_strdup(const char* s){char* p=calloc(strlen(s)+1,1);strcpy(p,s);return p;}
#define malloc poison_alloc
#define strdup own_strdup
static unsigned stats;
static FuriString* furi_string_alloc_printf(const char* f,...){FuriString* s=calloc(1,sizeof(*s));va_list a;va_start(a,f);vsnprintf(s->data,256,f,a);va_end(a);return s;}
static const char* furi_string_get_cstr(FuriString* s){return s->data;}
static void furi_string_printf(FuriString* s,const char* f,...){(void)s;(void)f;}
static void furi_string_free(FuriString* s){free(s);}
static Storage* furi_record_open(const char* n){(void)n;static Storage s;return &s;}
static void furi_record_close(const char* n){(void)n;}
static int storage_common_stat(Storage* s,const char* p,void* f){(void)s;(void)f;stats++;return strstr(p,"Other")?FSE_NOT_EXIST:FSE_OK;}
''' + struct + actual + r'''
int main(void){FuriString err={0};ValidatorIsFile* v=validator_is_file_alloc_init("/ext",".sub","Own");
 assert(validator_is_file_callback("own",&err,v) && !stats);
 assert(validator_is_file_callback("Other",&err,v));assert(!validator_is_file_callback("Taken",&err,v));validator_is_file_free(v);
 v=validator_is_file_alloc_init("/ext",".sub",NULL);assert(v->current_name==NULL);validator_is_file_free(v);return 0;}
''')
