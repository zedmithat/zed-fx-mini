#include "dj_link.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Synthetic Ethernet II frames, including optional FCS-sized trailing bytes. */
static uint8_t packet[160];
static uint8_t *const ip=packet+14, *const udp=packet+34, *const payload=packet+42;

static size_t fixture(bool beat)
{
    memset(packet,0,sizeof packet);
    memset(packet,0xff,6);
    packet[12]=8;
    ip[0]=0x45; ip[9]=17; ip[12]=169; ip[13]=254; ip[14]=1; ip[15]=2;
    ip[3]=28+(beat?96:54);
    udp[2]=0xc3; udp[3]=beat?0x51:0x50;
    udp[5]=ip[3]-20;
    memcpy(payload,"Qspt1WmJOL",10);
    payload[10]=beat?0x28:0x06;
    memcpy(payload+(beat?11:12),"CDJ-900NXS",10);
    if (beat) {
        payload[0x21]=1;
        payload[0x55]=0x10;
        payload[0x5a]=0x32;
        payload[0x5c]=1;
    } else payload[0x24]=1;
    return 14+ip[3];
}

int main(void)
{
    DjLink link={0};
    uint32_t t=UINT32_MAX-100u;
    size_t n=fixture(false);
    dj_link_update(&link,false,t);
    assert(!dj_link_receive(&link,packet,n,t));
    dj_link_update(&link,true,t);
    assert(link.status==DJ_WAIT_PLAYER);
    assert(dj_link_receive(&link,packet,n,t));
    assert(link.status==DJ_WAIT_BEAT && link.player==1 && !link.bpm100);
    n=fixture(true);
    for (size_t size=0;size<n;++size) assert(!dj_link_receive(&link,packet,size,t));
    for (int pos=1;pos<=4;++pos) {
        payload[0x5c]=(uint8_t)pos;
        dj_link_update(&link,true,t);
        assert(dj_link_receive(&link,packet,n+4,t));
        assert(link.status==DJ_LIVE && link.beat==pos && link.bpm100==12800);
        t+=469;
    }
    payload[0x55]=0x11;
    assert(dj_link_receive(&link,packet,n,t) && link.bpm100==13600);
    payload[0x55]=0x0f;
    assert(dj_link_receive(&link,packet,n,t) && link.bpm100==12000);
    payload[0x55]=0x20;
    assert(dj_link_receive(&link,packet,n,t) && link.bpm100==25600);
    payload[0x55]=0x10;
    payload[0x5b]=25;
    assert(dj_link_receive(&link,packet,n,t) && link.bpm100==12825);
    ip[15]=3;
    assert(!dj_link_receive(&link,packet,n,t));
    assert(link.beats==8 && link.announcements==1);
    n=fixture(false);
    assert(dj_link_receive(&link,packet,n,t+1000));
    dj_link_update(&link,true,t+1200);
    assert(link.status==DJ_WAIT_BEAT && !link.beat && !link.bpm100);
    dj_link_update(&link,true,t+6000);
    assert(link.status==DJ_WAIT_PLAYER && !link.player);
    n=fixture(true);
    uint8_t tagged[164]={0};
    tagged[12]=0x81;
    memcpy(tagged+16,packet+12,n-12);
    assert(dj_link_receive(&link,tagged,n+4,t+6010));
    dj_link_update(&link,false,t+6020);
    assert(link.status==DJ_NO_CABLE && !link.player && !link.bpm100 && !link.beat);
    dj_link_update(&link,true,t+6030);
    /* Reject a bad EtherType, version, IHL, fragment, non-UDP, size, port,
       signature, message type, mixer, invalid pitch, unknown tempo and beat. */
    const uint8_t bad[][2]={
        {12,0},{14,0x65},{14,0x44},{14,0x4f},{20,0x20},{21,1},{23,6},{17,12},
        {37,0x50},{39,100},{42,'X'},{52,0x06},{42+0x21,33},{42+0x55,0},
        {42+0x55,0x21},{42+0x5a,0},{42+0x5c,0},{42+0x5c,5}
    };
    for (size_t i=0;i<sizeof bad/sizeof bad[0];++i) {
        fixture(true);
        packet[bad[i][0]]=bad[i][1];
        assert(!dj_link_receive(&link,packet,n,t+6040));
    }
    fixture(true);
    payload[0x5a]=payload[0x5b]=0xff;
    assert(!dj_link_receive(&link,packet,n,t+6050));
    assert(link.status==DJ_WAIT_PLAYER);
    fixture(true);
    assert(dj_link_receive(&link,packet,n,t+6060) && link.status==DJ_LIVE);
    puts("PASS: CDJ keep-alive, beat 1-4, pitch, source lock, timeout, reconnect, tick wrap, VLAN, malformed frames");
}
