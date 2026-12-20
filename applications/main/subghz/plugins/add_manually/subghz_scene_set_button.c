#include <subghz/subghz_i.h>
#include <subghz/helpers/subghz_txrx_create_protocol_key.h>

bool subghz_scene_set_type_generate_protocol_from_infos(SubGhz* subghz);

#define TAG "SubGhzSetButton"

void subghz_scene_set_button_byte_input_callback(void* context) {
    SubGhz* subghz = context;

    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventByteInputDone);
}

void subghz_scene_set_button_on_enter(void* context) {
    SubGhz* subghz = context;

    uint8_t* byte_ptr = NULL;
    uint8_t byte_count = 0;

    switch(subghz->gen_info->type) {
    case GenFaacSLH:
        byte_ptr = &subghz->gen_info->faac_slh.btn;
        byte_count = sizeof(subghz->gen_info->faac_slh.btn);
        break;
    case GenKeeloq:
        byte_ptr = &subghz->gen_info->keeloq.btn;
        byte_count = sizeof(subghz->gen_info->keeloq.btn);
        break;
    case GenKeeloqSeed:
        byte_ptr = &subghz->gen_info->keeloq_seed.btn;
        byte_count = sizeof(subghz->gen_info->keeloq_seed.btn);
        break;
    case GenAlutechAt4n:
        byte_ptr = &subghz->gen_info->alutech_at_4n.btn;
        byte_count = sizeof(subghz->gen_info->alutech_at_4n.btn);
        break;
    case GenSomfyTelis:
        byte_ptr = &subghz->gen_info->somfy_telis.btn;
        byte_count = sizeof(subghz->gen_info->somfy_telis.btn);
        break;
    case GenSomfyKeytis:
        byte_ptr = &subghz->gen_info->somfy_keytis.btn;
        byte_count = sizeof(subghz->gen_info->somfy_keytis.btn);
        break;
    case GenKingGatesStylo4k:
        byte_ptr = &subghz->gen_info->kinggates_stylo_4k.btn;
        byte_count = sizeof(subghz->gen_info->kinggates_stylo_4k.btn);
        break;
    case GenBenincaARC:
        byte_ptr = &subghz->gen_info->beninca_arc.btn;
        byte_count = sizeof(subghz->gen_info->beninca_arc.btn);
        break;
    case GenJarolift:
        byte_ptr = &subghz->gen_info->jarolift.btn;
        byte_count = sizeof(subghz->gen_info->jarolift.btn);
        break;
    case GenSuperrollo:
        byte_ptr = &subghz->gen_info->superrollo.btn;
        byte_count = sizeof(subghz->gen_info->superrollo.btn);
        break;
    case GenDitecGOL4:
        byte_ptr = &subghz->gen_info->ditec_gol4.btn;
        byte_count = sizeof(subghz->gen_info->ditec_gol4.btn);
        break;
    case GenNiceFlorS:
        byte_ptr = &subghz->gen_info->nice_flor_s.btn;
        byte_count = sizeof(subghz->gen_info->nice_flor_s.btn);
        break;
    case GenSecPlus2:
        byte_ptr = &subghz->gen_info->sec_plus_2.btn;
        byte_count = sizeof(subghz->gen_info->sec_plus_2.btn);
        break;
    case GenPPA:
        byte_ptr = &subghz->gen_info->ppa.btn;
        byte_count = sizeof(subghz->gen_info->ppa.btn);
        break;
    case GenNeroRadio:
        byte_ptr = &subghz->gen_info->nero_radio.btn;
        byte_count = sizeof(subghz->gen_info->nero_radio.btn);
        break;
    // Not needed for these types
    case GenPhoenixV2:
    case GenData:
    case GenSecPlus1:
    case GenCameAtomo:
    default:
        subghz_scene_show_unsupported(subghz);
        return;
    }

    furi_assert(byte_ptr);
    furi_assert(byte_count > 0);

    // Setup view
    ByteInput* byte_input = subghz->byte_input;
    byte_input_set_header_text(byte_input, "Enter BUTTON in hex");
    byte_input_set_result_callback(
        byte_input,
        subghz_scene_set_button_byte_input_callback,
        NULL,
        subghz,
        byte_ptr,
        byte_count);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdByteInput);
}

bool subghz_scene_set_button_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubGhzCustomEventByteInputDone) {
            if(subghz->gen_info->type == GenNiceFlorS && subghz->gen_info->nice_flor_s.o_code &&
               subghz->gen_info->nice_flor_s.btn > 0x0Fu) {
                furi_string_set(subghz->error_str, "Button must fit in 4 bits for Nice O-Code.");
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneShowError);
                return true;
            }

            switch(subghz->gen_info->type) {
            case GenFaacSLH:
            case GenKeeloq:
            case GenKeeloqSeed:
            case GenAlutechAt4n:
            case GenSomfyTelis:
            case GenKingGatesStylo4k:
            case GenBenincaARC:
            case GenJarolift:
            case GenSuperrollo:
            case GenDitecGOL4:
            case GenNiceFlorS:
            case GenSomfyKeytis:
            case GenSecPlus2:
            case GenPPA:
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSetCounter);
                break;
            case GenNeroRadio:
                subghz_scene_set_type_generate_protocol_from_infos(subghz);
                break;
            // Not needed for these types
            case GenCameAtomo:
            case GenPhoenixV2:
            case GenData:
            case GenSecPlus1:
            default:
                subghz_scene_show_unsupported(subghz);
                return true;
            }

            consumed = true;
        }
    }
    return consumed;
}

void subghz_scene_set_button_on_exit(void* context) {
    SubGhz* subghz = context;

    // Clear view
    byte_input_set_result_callback(subghz->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(subghz->byte_input, "");
}
