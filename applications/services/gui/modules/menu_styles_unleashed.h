#pragma once

#include "menu_style_model.h"

void menu_style_unleashed_ps4_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_ps4_navigate(MenuStyleModel* model, InputKey key);

void menu_style_unleashed_c64_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_c64_navigate(MenuStyleModel* model, InputKey key);

void menu_style_unleashed_compact_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_compact_navigate(MenuStyleModel* model, InputKey key);

void menu_style_unleashed_coverflow_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_coverflow_navigate(MenuStyleModel* model, InputKey key);

void menu_style_unleashed_grid_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_grid_navigate(MenuStyleModel* model, InputKey key);

void menu_style_unleashed_macintosh_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_macintosh_navigate(MenuStyleModel* model, InputKey key);

void menu_style_unleashed_3d_draw(Canvas* canvas, MenuStyleModel* model);
size_t menu_style_unleashed_3d_navigate(MenuStyleModel* model, InputKey key);
