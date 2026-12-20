/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

//Alphanumeric keyboard window implementation

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "LCD.h"
#include "touch.h"
#include "font.h"
#include "keyboard.h"
#include "textbox.h"
#include "uitheme.h" //2.3 (maquette)

extern void Sleep(uint32_t);

static uint32_t kbdRqExit = 0;
static char txtbuf[33];
static char *presult;
static uint32_t maxlen;
static uint32_t lenTxt;
static uint32_t isChanged;
static uint32_t kbdCancelled; //2.4.6
static uint32_t CurPos;
static uint32_t iCount;
uint32_t color = UI_TEXT1;

#define KEYW 40
#define KEYH 40
#define KBDX0 15
#define KBDY0 50
#define KBDX(col) (KBDX0 + col * KEYW + 6 * col)
#define KBDY(row) (KBDY0 + row * KEYH + 6 * row)


void SetCursor(void){
int x;
    x=150+(CurPos)*23;
    if(x>23) LCD_FillRect((LCDPoint){x-23,32},(LCDPoint){x+46,35}, UI_BG);//delete the old cursor
    else LCD_FillRect((LCDPoint){x,32},(LCDPoint){x+46,35}, UI_BG);//delete the old cursor
    LCD_FillRect((LCDPoint){x,32},(LCDPoint){x+23,35}, UI_ACCENT);// Set new cursor
}

void WriteText(void){
    for(iCount=0;iCount<lenTxt;iCount++){
        FONT_Write_N(FONT_FRANBIG, color, UI_BG, 150+23*iCount, 5, &txtbuf[iCount],1);
    }
    SetCursor();
}

static uint32_t kbdEx = 0; //2.4.2 : extra keys (space - / .), empty text allowed

static void KeybPut(char ch)
{
    isChanged=1;
    txtbuf[CurPos] = ch;//overwrite
    color = UI_TEXT1;
    LCD_FillRect((LCDPoint){150+(CurPos)*23,5},(LCDPoint){173+(CurPos)*23,33}, UI_BG);// delete the old character
    if(CurPos+1>lenTxt) {   // typed past the end: extend and terminate the text
        lenTxt=CurPos+1;
        txtbuf[lenTxt]='\0';
    }
    if(CurPos<maxlen-1)   CurPos++;

    WriteText();
}

static void KeybHitCb(const TEXTBOX_t* tb)
{
    KeybPut(tb->text[0]);
}

static void KeybHitSpaceCb(void)
{
    KeybPut(' ');
}

static void KeybHitBackspaceCb(void)
{
 uint32_t pos;
    if (kbdEx && lenTxt == 1)
    {   //2.4.2 : the last character can be removed too
        txtbuf[0] = '\0';
        lenTxt = 0;
        CurPos = 0;
        isChanged = 1;
        LCD_FillRect(LCD_MakePoint(150, 5),LCD_MakePoint(479 , 46),UI_BG);
        WriteText();
        return;
    }
    if(CurPos>0) CurPos-=1;
    if (lenTxt <=1)
        return;
    lenTxt-=1;
    isChanged=1;
    pos=CurPos;
    while  (txtbuf[pos]!='\0'){
        txtbuf[pos]=txtbuf[pos+1];
        pos++;
    }
    color = UI_TEXT1;
    LCD_FillRect(LCD_MakePoint(150, 5),LCD_MakePoint(479 , 46),UI_BG);//delete the old text
    WriteText();
}

static void KeybHitLeftCb(void){
    if(CurPos>0) {
        CurPos--;
        SetCursor();
    }
}

static void KeybHitRightCb(void){
    if(CurPos+1<lenTxt || (kbdEx && CurPos<lenTxt && CurPos+1<maxlen)) {
        CurPos++;
        SetCursor();
    }
}

static void KeybHitOKCb(void)
{
    if (strlen(txtbuf) != 0 || kbdEx)
    {
        strcpy(presult, txtbuf);
        kbdRqExit = 1;
    }
    isChanged = kbdEx ? isChanged : strlen(txtbuf);
}

static void KeybHitCancelCb(void)
{
    txtbuf[0] = '\0';
    isChanged=0;
    kbdCancelled = 1;
    kbdRqExit = 1;
}

//This array is placed in flash memory, so any changes in its contents are prohibited. All the fields
//should be properly filled during the compile time
static const TEXTBOX_t tb_keybal[] = {
    (TEXTBOX_t){ .x0 = KBDX(0), .y0 = KBDY(0), .text = "1", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[1] },
    (TEXTBOX_t){ .x0 = KBDX(1), .y0 = KBDY(0), .text = "2", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[2] },
    (TEXTBOX_t){ .x0 = KBDX(2), .y0 = KBDY(0), .text = "3", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[3] },
    (TEXTBOX_t){ .x0 = KBDX(3), .y0 = KBDY(0), .text = "4", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[4] },
    (TEXTBOX_t){ .x0 = KBDX(4), .y0 = KBDY(0), .text = "5", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[5] },
    (TEXTBOX_t){ .x0 = KBDX(5), .y0 = KBDY(0), .text = "6", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[6] },
    (TEXTBOX_t){ .x0 = KBDX(6), .y0 = KBDY(0), .text = "7", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[7] },
    (TEXTBOX_t){ .x0 = KBDX(7), .y0 = KBDY(0), .text = "8", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[8] },
    (TEXTBOX_t){ .x0 = KBDX(8), .y0 = KBDY(0), .text = "9", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[9] },
    (TEXTBOX_t){ .x0 = KBDX(9), .y0 = KBDY(0), .text = "0", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[10] },

    (TEXTBOX_t){ .x0 = KBDX(0), .y0 = KBDY(1), .text = "Q", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[11] },
    (TEXTBOX_t){ .x0 = KBDX(1), .y0 = KBDY(1), .text = "W", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[12] },
    (TEXTBOX_t){ .x0 = KBDX(2), .y0 = KBDY(1), .text = "E", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[13] },
    (TEXTBOX_t){ .x0 = KBDX(3), .y0 = KBDY(1), .text = "R", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[14] },
    (TEXTBOX_t){ .x0 = KBDX(4), .y0 = KBDY(1), .text = "T", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[15] },
    (TEXTBOX_t){ .x0 = KBDX(5), .y0 = KBDY(1), .text = "Y", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[16] },
    (TEXTBOX_t){ .x0 = KBDX(6), .y0 = KBDY(1), .text = "U", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[17] },
    (TEXTBOX_t){ .x0 = KBDX(7), .y0 = KBDY(1), .text = "I", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[18] },
    (TEXTBOX_t){ .x0 = KBDX(8), .y0 = KBDY(1), .text = "O", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[19] },
    (TEXTBOX_t){ .x0 = KBDX(9), .y0 = KBDY(1), .text = "P", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[20] },

    (TEXTBOX_t){ .x0 = KBDX(0), .y0 = KBDY(2), .text = "A", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[21] },
    (TEXTBOX_t){ .x0 = KBDX(1), .y0 = KBDY(2), .text = "S", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[22] },
    (TEXTBOX_t){ .x0 = KBDX(2), .y0 = KBDY(2), .text = "D", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[23] },
    (TEXTBOX_t){ .x0 = KBDX(3), .y0 = KBDY(2), .text = "F", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[24] },
    (TEXTBOX_t){ .x0 = KBDX(4), .y0 = KBDY(2), .text = "G", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[25] },
    (TEXTBOX_t){ .x0 = KBDX(5), .y0 = KBDY(2), .text = "H", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[26] },
    (TEXTBOX_t){ .x0 = KBDX(6), .y0 = KBDY(2), .text = "J", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[27] },
    (TEXTBOX_t){ .x0 = KBDX(7), .y0 = KBDY(2), .text = "K", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[28] },
    (TEXTBOX_t){ .x0 = KBDX(8), .y0 = KBDY(2), .text = "L", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[29] },
    (TEXTBOX_t){ .x0 = KBDX(9), .y0 = KBDY(2), .text = "_", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[30] },


    (TEXTBOX_t){ .x0 = KBDX(0), .y0 = KBDY(3), .text = "Z", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[31] },
    (TEXTBOX_t){ .x0 = KBDX(1), .y0 = KBDY(3), .text = "X", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[32] },
    (TEXTBOX_t){ .x0 = KBDX(2), .y0 = KBDY(3), .text = "C", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[33] },
    (TEXTBOX_t){ .x0 = KBDX(3), .y0 = KBDY(3), .text = "V", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[34] },
    (TEXTBOX_t){ .x0 = KBDX(4), .y0 = KBDY(3), .text = "B", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[35] },
    (TEXTBOX_t){ .x0 = KBDX(5), .y0 = KBDY(3), .text = "N", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[36] },
    (TEXTBOX_t){ .x0 = KBDX(6), .y0 = KBDY(3), .text = "M", .font = FONT_FRANBIG, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[37] },

    (TEXTBOX_t){ .x0 = KBDX(8), .y0 = KBDY(3), .text = "<-", .font = FONT_FRANBIG, .width = 2* KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_RGB(200,0,0), .cb = KeybHitBackspaceCb, .next = (void*)&tb_keybal[38] },
    (TEXTBOX_t){ .x0 = KBDX(4), .y0 = KBDY(4)+4, .text = "<", .font = FONT_FRANBIG, .width =  KEYW, .height = 30, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_GRAY, .cb = KeybHitLeftCb, .next = (void*)&tb_keybal[39] },
    (TEXTBOX_t){ .x0 = KBDX(6), .y0 = KBDY(4)+4, .text = ">", .font = FONT_FRANBIG, .width =  KEYW, .height = 30, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_GRAY, .cb = KeybHitRightCb, .next = (void*)&tb_keybal[40] },
    (TEXTBOX_t){ .x0 = KBDX(0), .y0 = KBDY(4) + 4, .text = "Cancel", .font = FONT_FRAN, .border = 1, .center = 1, .width = 90, .height = 32,
                 .fgcolor = LCD_BLUE, .bgcolor = LCD_YELLOW, .cb = KeybHitCancelCb, .next = (void*)&tb_keybal[41] },
    (TEXTBOX_t){ .x0 = KBDX(7), .y0 = KBDY(4) + 4, .text = "OK", .font = FONT_FRANBIG, .border = 1, .center = 1, .width = 90, .height = 32,
                 .fgcolor = LCD_YELLOW, .bgcolor = LCD_RGB(0,128,0), .cb = KeybHitOKCb, },

};
#define KBDNUMKEYS (sizeof(tb_keybal) / sizeof(TEXTBOX_t))

//2.4.2 : extra keys for names (OSL profiles)
static const TEXTBOX_t tb_keyextra[] = {
    (TEXTBOX_t){ .x0 = KBDX(7), .y0 = KBDY(3), .text = "Spc", .font = FONT_FRAN, .width = KEYW, .height = KEYH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = KeybHitSpaceCb, .next = (void*)&tb_keyextra[1] },
    (TEXTBOX_t){ .x0 = KBDX(2), .y0 = KBDY(4)+4, .text = "-", .font = FONT_FRANBIG, .width = KEYW, .height = 30, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keyextra[2] },
    (TEXTBOX_t){ .x0 = KBDX(3), .y0 = KBDY(4)+4, .text = "/", .font = FONT_FRANBIG, .width = KEYW, .height = 30, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keyextra[3] },
    (TEXTBOX_t){ .x0 = KBDX(5), .y0 = KBDY(4)+4, .text = ".", .font = FONT_FRANBIG, .width = KEYW, .height = 30, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_BTN, .cb = (void(*)(void))KeybHitCb, .cbparam = 1, .next = (void*)&tb_keybal[0] }, //then the normal keys
};




uint32_t KeyboardCancelled(void)
{
    return kbdCancelled;
}

uint32_t KeyboardWindowEx(char* buffer, uint32_t max_len, const char* header_text)
{
    kbdEx = 1;
    uint32_t r = KeyboardWindow(buffer, max_len, header_text);
    kbdEx = 0;
    return r;
}

uint32_t KeyboardWindow(char* buffer, uint32_t max_len, const char* header_text)
{
uint32_t CursorPosition;
    LCD_Push(); //Store current LCD bitmap
    LCD_FillAll(UI_BG);

    kbdRqExit = 0;
    isChanged = 0;
    kbdCancelled = 0;
    if (max_len > (sizeof(txtbuf) - 1))
        maxlen = sizeof(txtbuf) - 1;
    else maxlen = max_len;
    memcpy(txtbuf, buffer, maxlen);
    txtbuf[maxlen] = '\0';
    presult = buffer;
    color=LCD_WHITE;
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, KBDX0, 0, header_text);
    LCD_FillRect(LCD_MakePoint(150, 5),LCD_MakePoint(479 , 46),UI_BG);
    lenTxt=strlen(txtbuf);
    CurPos=0;
    if (kbdEx)  //2.4.2 : edit at the end of the text
        CurPos = (lenTxt < maxlen) ? lenTxt : maxlen - 1;
    WriteText();

    TEXTBOX_CTX_t keybd_ctx;
    TEXTBOX_InitContext(&keybd_ctx);

    TEXTBOX_Append(&keybd_ctx, kbdEx ? (TEXTBOX_t*)tb_keyextra : (TEXTBOX_t*)tb_keybal); //Append the very first element of the list in the flash.
                                                      //It is enough since all the .next fields are filled at compile time.
    TEXTBOX_DrawContext(&keybd_ctx);

    for(;;)
    {
        if (TEXTBOX_HitTest(&keybd_ctx))
        {
            Sleep(50);
        }
        if (kbdRqExit)
            break;
        Sleep(10);
    }

    while(TOUCH_IsPressed())
        Sleep(0);
    LCD_Pop(); //Restore last saved LCD bitmap
    return isChanged;
}
