#pragma once
#include "machine.h"

enum { MIDI_OFF, MIDI_WAIT, MIDI_LINK, MIDI_ERROR };
void midi_preview(Machine *m);
void midi_span(Machine *m,unsigned end);
void midi_stop(Machine *m);
void midi_panic(Machine *m);
void usb_midi_toggle(Machine *m);
int usb_midi_send(Machine *m);
int usb_midi_poll(Machine *m);
int midi_receive(Machine *m,const uint8_t *data,unsigned bytes);
