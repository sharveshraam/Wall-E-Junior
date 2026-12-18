#ifndef WALL_E_JUNIOR_OLED_DISPLAY_H
#define WALL_E_JUNIOR_OLED_DISPLAY_H
#include <stdbool.h>
bool wej_oled_init(void);
bool wej_oled_show(const char* line1, const char* line2);
void wej_oled_deinit(void);
#endif
