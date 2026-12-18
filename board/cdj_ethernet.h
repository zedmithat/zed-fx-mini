#ifndef CDJ_ETHERNET_H
#define CDJ_ETHERNET_H

#include "dj_link.h"

extern DjLink cdj_link;
void cdj_ethernet_init(void);
void cdj_ethernet_poll(uint32_t now);

#endif
