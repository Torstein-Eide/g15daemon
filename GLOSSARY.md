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

**Buffer type**: the 4 bytes a client sends after the hello
(`G15PROTO_BUF_*`: "GBUF" pixels, "RBUF" libg15render canvas, "WBUF"
WBMP). It fixes the frame length for the whole connection.

**Frame**: one full LCD image from a client, of the length its buffer
type sets (`G15PROTO_FRAME_*`).

**Command**: one byte a client sends as TCP urgent (`MSG_OOB`) data,
outside the frame stream. Its value is `G15DAEMON_*` in
`g15daemon_client.h`; `g15proto_decode_cmd()` reads it. Some commands
get a one-byte urgent answer.

**Key handler**: the one client that takes all key presses
(`G15DAEMON_KEY_HANDLER`, `g15daemon_t.remote_keyhandler_sock`). While
it is set, keys do not go to uinput, and that client's M-key LED
command writes the LEDs at once.

**Screen state**: what a screen wants applied when it is in front: its
frame (`lcd_t.buf`), contrast and M-key LEDs. `screen.c` sets it; the
draw thread applies it.

**Config store**: g15daemon.conf in memory (`cfg.c`). Sections hold
keys; each value records its origin (`G15_CFG_FROM_FILE`, `_DEFAULT`,
`_CHANGED`). At clean shutdown the store merges its defaults and
changes into the file as it is on disk. Callers use the
`g15daemon_cfg_*` calls only; values are copied out, never lent.

**Held keys**: every key that is down, as a `G15_KEY_*` mask. Plugins
get it in `plugin_event_t.value`, and clients on the wire get it.

**Pressed keys**: the held keys that went down with this event
(`plugin_event_t.pressed`, found by `keys.c`). Act on these, not on
the held keys, or a key held down acts again each time another key
changes.

**Tap and hold**: a release of the cycle key less than 500 ms after its
press is a tap and cycles the screens. A longer one is a hold: the
screen in front gets a press and a release of the cycle key instead.
`g15daemon_keys_step()` decides.

**Backlight level**: the global LCD and keyboard light levels
(`g15daemon_t.lcd_backlight_state`, `kb_backlight_state`, 0-2), set
only through `backlight.c`. They are what the user wants, also while
the light is forced dark.

**Idle dark**: lights forced dark without a change to their level
(`g15daemon_t.backlight_idle`): the LCD while the session is idle and
at poweroff (`g15_plugin_logind.c`). On wake the level comes back.
