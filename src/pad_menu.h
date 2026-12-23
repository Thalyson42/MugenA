#ifndef MUGEN_PAD_MENU_H
#define MUGEN_PAD_MENU_H

/* Android supplies the same command catalogue used by the touch editor.
 * Snapshot once on entry and after edits, never during drawing. */
enum { PAD_MENU_SLOTS = 16, PAD_CHOICES = 64, PAD_LABEL = 48 };
typedef struct {
    char labels[PAD_MENU_SLOTS + PAD_CHOICES][PAD_LABEL];
    int count;
} PadMenu;

int Mugen_AndroidPadMenu(PadMenu *menu, int player, int slot, int choice);
void AndroidPad_Publish(int player, int mask);
void AndroidTouch_Publish(int player, int mask);
void AndroidPad_Poll(void);
const int *AndroidPad_Keys(int player);
int AndroidPad_Command(const int *keys, unsigned int code);
const int *AndroidPad_ExtraKeys(int player);
#endif
