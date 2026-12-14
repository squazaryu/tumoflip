#pragma once

#include <stddef.h>
#include <stdint.h>

#include <gui/canvas.h>
#include <gui/icon_animation.h>
#include <input/input.h>

#include "menu.h"

/* The subset of the menu model the Unleashed layout ports read. It mirrors
 * the upstream plugin ABI, while menu.c keeps its private growable item array. */
typedef struct {
    const char* label;
    IconAnimation* icon;
    uint32_t index;
    MenuItemCallback callback;
    void* callback_context;
} MenuItem;

typedef struct {
    MenuItem* items;
    size_t count;
    size_t position;
    size_t scroll_counter;
    size_t offset;
} MenuStyleModel;
