#ifndef MENU_H
#define MENU_H

/* The list of games; runs the chosen ones. Returns when the player closes the program. */
void menu_run(void);

/* The keys (scan code << 8 | character) that replace the up, left, right and down arrows in a game which does
 * not know the arrows; NULL if it needs no help. */
const int *menu_arrows(const char *program);

#endif
