"""Actual native page-editor callbacks; only synthetic widgets/settings are supplied."""
import re
import unittest
from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.render_weather_native import function
from tools.tumoflip.test_panel_layout import ROOT, model

SOURCE = ROOT / 'applications/settings/desktop_settings/scenes/desktop_settings_scene_pages.c'


def fixture():
    source = SOURCE.read_text() if SOURCE.exists() else ''
    body = model() + r'''
typedef struct DesktopSettingsApp DesktopSettingsApp;
typedef struct {DesktopSettingsApp*context;unsigned index,count;const char*text;}VariableItem;
typedef struct {VariableItem items[5];unsigned selected;}VariableItemList;
struct DesktopSettingsApp{DesktopPanelLayoutRecord layout;bool layout_dirty,supports_layout;VariableItemList*variable_item_list;void*view_dispatcher;};
#define DESKTOP_PANEL_KEEP_ONE 1001
static unsigned events;
void*variable_item_get_context(VariableItem*i){return i->context;}
unsigned variable_item_get_current_value_index(VariableItem*i){return i->index;}
unsigned variable_item_list_get_selected_item_index(VariableItemList*l){return l->selected;}
VariableItem*variable_item_list_get(VariableItemList*l,unsigned index){assert(index<5);return &l->items[index];}
void variable_item_set_current_value_index(VariableItem*i,unsigned index){assert(index<i->count);i->index=index;}
void variable_item_set_current_value_text(VariableItem*i,const char*t){i->text=t;}
void variable_item_set_values_count(VariableItem*i,unsigned n){assert(n>=1&&n<=5);i->count=n;}
void view_dispatcher_send_custom_event(void*d,unsigned event){(void)d;assert(event==DESKTOP_PANEL_KEEP_ONE);events++;}
'''
    for match in re.finditer(r'^static const char\* const desktop_pages_.*?;', source, re.M | re.S):
        body += '\n' + match.group()
    for signature in ('static void desktop_settings_pages_refresh(', 'static void desktop_settings_pages_changed('):
        body += '\n' + (function(source, signature) if signature in source else signature.replace('static ', '') + ('DesktopSettingsApp*);' if 'refresh' in signature else 'VariableItem*);'))
    return body


class PanelPagesSceneTests(unittest.TestCase):
    def test_device_editor_updates_order_start_count_and_rejects_the_last_hide(self):
        native(fixture() + r'''
int main(void){
 VariableItemList list={0};DesktopSettingsApp app={.layout={.layout=desktop_panel_layout_default()},.variable_item_list=&list};
 for(unsigned i=0;i<5;i++){list.items[i].context=&app;list.items[i].count=5;}
 desktop_settings_pages_refresh(&app);
 list.selected=3;list.items[3].index=1;desktop_settings_pages_changed(&list.items[3]);
 assert(!app.layout_dirty&&app.layout.layout.count==3);
 app.supports_layout=true;desktop_settings_pages_changed(&list.items[3]);
 assert(app.layout_dirty&&app.layout.layout.pages[0]==DesktopPanelPageTime);
 assert(list.items[4].count==4&&list.items[4].index==1);
 list.selected=4;list.items[4].index=0;desktop_settings_pages_changed(&list.items[4]);
 assert(app.layout.layout.start==DesktopPanelPageTime);
 list.selected=3;list.items[3].index=0;desktop_settings_pages_changed(&list.items[3]);
 assert(app.layout.layout.start==DesktopPanelPageStatus&&list.items[4].count==3);
 for(unsigned page=1;page<3;page++){list.selected=page;list.items[page].index=0;desktop_settings_pages_changed(&list.items[page]);}
 assert(app.layout.layout.count==1);app.layout_dirty=false;
 list.selected=0;list.items[0].index=0;desktop_settings_pages_changed(&list.items[0]);
 assert(!app.layout_dirty&&events==1&&app.layout.layout.count==1&&list.items[0].index==1);
 assert(!strcmp(list.items[4].text,"Status"));return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
