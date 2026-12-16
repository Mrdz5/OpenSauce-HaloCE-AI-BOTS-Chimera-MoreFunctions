#include <stddef.h>

#ifndef __OPENSAUCE_DEFS_H
#define __OPENSAUCE_DEFS_H
#pragma once

/* 
 * Estructuras extraídas de project_yellow_global_definitions.hpp (OpenSauce)
 * Sirven para leer el tag 'gelo' directamente desde la memoria del mapa en OpenCE.
 * Usamos 'pack(1)' para evitar que el compilador agregue bytes de relleno (padding).
 */

#pragma pack(push, 1)

// Estructura de una nueva función de script (new_functions)
struct os_script_function_definition {
    char name[64];         // tag_string name[2] (64 bytes en total)
    short index;           // int16 index
    short return_type;     // hs_type return_type
    long parameters_count; // TAG_TBLOCK parameters (parte 1: count)
    void *parameters_addr; // TAG_TBLOCK parameters (parte 2: address)
};

// Estructura de una nueva variable global (new_globals)
struct os_script_global_definition {
    char name[64];         // tag_string name[2]
    short index;           // int16 index
    short type;            // hs_type type
};

// El bloque contenedor de scripting dentro del tag 'gelo'
struct os_scripting_definitions {
    long new_functions_count;
    void *new_functions_addr; // Puntero a un array de os_script_function_definition
    
    long new_globals_count;
    void *new_globals_addr;   // Puntero a un array de os_script_global_definition
};

// Estructura de un Tag Reference (16 bytes en 32-bit)
struct os_tag_reference {
    unsigned int group_tag;
    unsigned int tag_index;
    unsigned int pad[2];
};

// Estructura de un UI Widget dentro del tag 'yelo'
struct os_project_yellow_scripted_ui_widget {
    char name[32];
    struct os_tag_reference definition; // tag_reference 'DeLa'
    unsigned int future_flags;
    unsigned int pad[4]; // TAG_PAD(tag_block, 2)
};

// El tag 'gelo' (project_yellow_globals) simplificado.
// El bloque de scripting (yelo_scripting) se encuentra en el byte offset 184 (0xB8).
struct os_project_yellow_ui {
    unsigned int pad_ref[12]; // 48
    unsigned int pad32;       // 4
    unsigned int scripted_widgets_count;
    struct os_project_yellow_scripted_ui_widget *scripted_widgets_addr;
};

struct os_project_yellow_globals {
    short version;
    unsigned short flags;
    unsigned int base_address;
    char mod_name[32];
    
    struct os_tag_reference explicit_references; // 40
    unsigned int pad1[8];                        // 56
    unsigned int pad2[2];                        // 88
    
    struct os_project_yellow_ui ui;              // 96 (mide 60 bytes)
    unsigned int pad_net[7];                     // 156 (mide 28 bytes)
    
    struct os_scripting_definitions yelo_scripting; // 184
};



// El tag 'yelo' (project_yellow) simplificado hasta el UI
struct os_project_yellow {
    short version;
    unsigned short flags;
    
    struct os_tag_reference yelo_globals;       // 4
    struct os_tag_reference game_globals;       // 20
    struct os_tag_reference explicit_references;// 36
    unsigned int build_info_count;              // 52
    void *build_info_addr;                      // 56
    unsigned int pad1[10];                      // 60 (TAG_PAD int32, 10)
    
    struct {                                    // 100 (ui)
        unsigned int scripted_widgets_count;
        struct os_project_yellow_scripted_ui_widget *scripted_widgets_addr;
        unsigned int pad2[4];                   // TAG_PAD int32, 4
    } ui;
};

_Static_assert(offsetof(struct os_project_yellow, ui.scripted_widgets_count) == 100,
               "ui.scripted_widgets debe estar en 100");

_Static_assert(sizeof(struct os_project_yellow_scripted_ui_widget) == 68,
               "El widget debe medir 68 bytes");

_Static_assert(offsetof(struct os_project_yellow_globals, ui.scripted_widgets_count) == 148,
               "ui.scripted_widgets en gelo debe estar en 148");

_Static_assert(offsetof(struct os_project_yellow_globals, yelo_scripting) == 184,
               "yelo_scripting debe estar en 184");

#pragma pack(pop)

#endif // __OPENSAUCE_DEFS_H