# Glossary

Domain terms used in the code, commits and reviews.

**Screen**: one client's LCD buffer and its state: an `lcdnode_t` with
its `lcd_t`. A connected TCP client or an LCD plugin (Clock) owns one.
Its stable name comes from `g15daemon_screen_name()`.

**Foreground**: the screen whose buffer the draw thread writes to the
LCD (`g15daemon_t.current`). Only `foreground.c` changes it, except
for the first screen that `ll_lcdlist_init()` creates.

**User selection**: the screen the user last picked with the cycle key
(L1, or MR). It is kept as `Last Selected` in `[Screen Priority]` of
g15daemon.conf, and as `lcd_t.usr_foreground` while it is in front. A
known screen that connects does not take the foreground while the user
selection is connected.

**Known screen**: a screen name seen before, stored as `Known.<name>`
in `[Screen Priority]`. A screen that is not known takes the foreground
when it connects.

**Popup**: a screen that asks for the foreground with
`CLIENT_CMD_SWITCH_PRIORITIES` (g15notifications, g15media toasts).

**Popup return**: the screen a popup covered (`lcdnode_t.return_to`).
When the popup closes, that screen comes back to the front. Stacked
popups pass the pointer down, so closing them in any order ends on the
first covered screen.

**Never select**: a screen that the cycle key skips
(`lcd_t.never_select`, set by `CLIENT_CMD_NEVER_SELECT`).
