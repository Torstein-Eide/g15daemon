#ifndef STUBS_BACKLIGHT_H
#define STUBS_BACKLIGHT_H

/* the stub keyboard: its current levels, and what g15daemon did to it */
extern unsigned int stub_lcd, stub_kb;
extern int stub_nset_lcd, stub_nset_kb;
extern int stub_set_unlocked;	/* writes made without g15lib_mutex */
extern int stub_get_error;	/* get*Brightness() fail with this if not 0 */

void stub_backlight_init(void);
void stub_backlight_reset(unsigned int lcd, unsigned int kb);

#endif /* STUBS_BACKLIGHT_H */
