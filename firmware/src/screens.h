#pragma once
#include "ui.h"

extern Screen* scrHome;
extern Screen* scrLuci;
extern Screen* scrGovee;
extern Screen* scrServices;
extern Screen* scrSystem;
extern Screen* scrSsh;
extern Screen* scrSettings;
extern Screen* scrCommands;
extern Screen* scrMeross;
extern Screen* scrSpeedtest;
extern Screen* scrPihole;
extern Screen* scrDocker;
extern Screen* scrHa;
extern Screen* scrWol;
extern Screen* scrAlerts;

void openGoveeGraph(const String& name);
void openTextView(const String& title, const String& path);
