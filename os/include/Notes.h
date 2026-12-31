#pragma once
#include "Paint.h"
namespace notes {

bool ready();
void park();

bool emergencySave();
void open();
void resume();

void create(bool checklist);
bool checklist(const char* name);

void tick(uint32_t now,bool canSave=true);
void draw(ui::Scene& scene,uint32_t now,bool smooth=true);
void key(int k);
bool editing();
bool back();
bool busy();

bool unsaved();
}
