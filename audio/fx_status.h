#pragma once
#include "fx_engine.h"
void tape_status(const FxControlBus *c,FxStatusText *t);
void filter_status(const FxControlBus *c,FxStatusText *t);
void roll_status(const FxControlBus *c,FxStatusText *t);
void plate_status(const FxControlBus *c,FxStatusText *t);
void dub_status(const FxControlBus *c,FxStatusText *t);
void dark_status(const FxControlBus *c,FxStatusText *t);
void gate_status(const FxControlBus *c,FxStatusText *t);
void drive_status(const FxControlBus *c,FxStatusText *t);
void spiral_status(const FxControlBus *c,FxStatusText *t);
void shimmer_status(const FxControlBus *c,FxStatusText *t);
void reverse_status(const FxControlBus *c,FxStatusText *t);
void comb_status(const FxControlBus *c,FxStatusText *t);
void freeze_status(const FxControlBus *c,FxStatusText *t);
