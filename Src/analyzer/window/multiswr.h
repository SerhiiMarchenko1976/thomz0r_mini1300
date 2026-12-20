/*
 *   2.4.6 : band sets of Multi SWR, also used by Find Freq.
 */
#ifndef MULTISWR_H_
#define MULTISWR_H_

#include <stdint.h>

#define MS_LIST_MAX 12

typedef struct
{
    char name[16];
    int n;
    char bname[MS_LIST_MAX][11];
    uint32_t f0[MS_LIST_MAX], f1[MS_LIST_MAX];
    uint8_t on[MS_LIST_MAX];
} MS_BANDLIST;

//Set index : 0.. for the built-in sets, 100 + n for the user set n (1..10)
int MS_GetBands(int idx, MS_BANDLIST *bl);           //1 if the set exists
int MS_ChooseSet(const char *title, int idx);        //screen with all the sets, returns the chosen index or -1
//Name of the band (and channel for CB, PMR446, LPD433) that contains hz, "" if none
void MS_BandName(uint32_t hz, char *out);
int MS_FreqKeypad(const char *title, uint32_t *hz);   //MHz keypad, 1 if OK

#endif
