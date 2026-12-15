#!/usr/bin/env python3
"""PedSwitcher. Pages 0 Home, 1 Change my look, 2 Copy from. See app.c for text bindings."""
import os, sys
FB = os.environ.get('FB') or os.path.join(os.path.expanduser('~'), 'Documents/PersonalProjects/GTA6/FruitBasket')
sys.path.insert(0, os.path.join(FB, 'sdk/layout'))
from phonekit import App, look
import phonekit.app as phonekit_app
from phonekit.look import pt
from phonekit.ui import *
sys.path.insert(0, os.path.join(FB, 'apps'))
from author import ABOUT, CREDITS

app = App(name='PedSwitcher', slug='pedswap', glyph='APP_ICON_CONTACTS_SMALL', icon=os.path.join(os.path.dirname(__file__), 'icon.png'),
          about=ABOUT, credits=CREDITS, version='0.1.9', changes="Fork 0.1.9: background auto-reapply now runs with the phone closed (PHONE_NATIVE_ANY_TIME); only differing pieces are re-staged, with one retry each. 0.1.8 shipped labelled 0.1.7.",
          game='01.002.001',
          requires=[('FruitBasket 0.2.9 or newer', 'github.com/hadobedo/FruitBasket')],
          description="Copy another ped's look onto Jason or Lucia", **look.app_args())
app.parents = {2: 1}
look.use(app, {0: 'PedSwitcher', 1: 'Change my look', 2: 'Copy from'})

def link(name, text_, n, sep=True, value=None):
    """A row that opens page n (a chevron on the right; value: TEXT(value) left of it)."""
    x = pt(15)
    k = [rect('RECT_Cell', color=look.CELL, lp=FILL()), rect('RECT_Hilite', color=look.HILITE, lp=FILL(), binding=look.focus_binding()),
         label('TXT_Cell', text_, 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(x, 0, pt(30), 0)), color=look.INK if value is not None else look.LINK, size=pt(17)),
         label('TXT_Chev', '\u203a', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(0, 0, pt(15), 0)), color=look.GRAY, size=pt(22), halign='RIGHT')]
    if value is not None:
        k.append(label('TXT_Value', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(pt(120), 0, pt(36), 0)), color=look.GRAY, size=pt(15),
                       halign='RIGHT', wrap=True, binding=bind_text(TEXT(value))))
    if sep: k.append(look.hair('RECT_Sep', LP(h=3, va='VALIGN_BOTTOM', m=(x, 0, 0, 0))))
    return panel(name, k, LP(h=pt(44)), page_link(n))
def button(name, text_, ev, sep=True): return look.cell(name, text_, text_color=look.LINK, ev=ev, sep=sep)
def choice(name, text_, i, ev, sep=True): return look.cell(name, text_, value_binding=bind_text(TEXT(i)), ev=ev, adjust=True, sep=sep)
def note():
    return label('TXT_Note', ' ', 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', m=(pt(15), pt(8), 0, 0)), color=look.INK,
                 size=pt(13), binding=bind_text(TEXT(2)), wrap=True)
def hint(name, text_):
    return label(name, text_, 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', m=(pt(15), pt(6), 0, 0)), color=look.GRAY, size=pt(12), wrap=True)

def live_cell(name, t, ev=None, color=None, sep=True):
    """A row whose text is TEXT(t) (app.c); ev: a button (Cross posts it)."""
    x = pt(15)
    k = [rect('RECT_Cell', color=look.CELL, lp=FILL())]
    if ev: k.append(rect('RECT_Hilite', color=look.HILITE, lp=FILL(), binding=look.focus_binding()))
    k.append(label('TXT_Cell', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(x, 0, pt(15), 0)), color=color or look.INK,
                   size=pt(17), binding=bind_text(TEXT(t))))
    if sep: k.append(look.hair('RECT_Sep', LP(h=3, va='VALIGN_BOTTOM', m=(x, 0, 0, 0))))
    return panel(name, k, LP(h=pt(44)), [focusable(), selectable(event(ev))] if ev else [])

@app.screen
def screen():
    main = look.group('Main', [
        link('ROW_GoLook', 'Change my look', 1),
        button('ROW_Cleanup', 'Remove leftover peds', 'PEDSWAP_CLEANUP', sep=False)])
    status = look.group('Status', [
        live_cell('ROW_Playing', 0),                                   # "Playing as Jason"
        button('ROW_Default', 'Back to my own look', 'PEDSWAP_RESET', sep=False)])
    return stack('STACK_Home', [look.section('TXT_Main', ' '), main, look.section('TXT_Status', 'Status'), status, note(),
                                hint('TXT_NormalHint', 'Stand-ins are off for now. The game could save with the wrong character. '
                                     'You can still change how Jason or Lucia looks.')], LP(), padding=0)

@app.page(1)
def looks():
    src = look.group('From', [link('ROW_From', 'Copy from', 2, sep=False, value=4)])   # a ped on the list, or someone nearby
    wear = look.group('Wear', [
        button('ROW_Clothes', 'Their clothes', 'PEDSWAP_CLOTHES'),
        button('ROW_Body', 'Their body shape', 'PEDSWAP_BODY'),
        button('ROW_BodyClothes', 'Their body and clothes', 'PEDSWAP_BODYCLOTHES'),
        button('ROW_Head', 'Their head and hair', 'PEDSWAP_HEAD'),
        button('ROW_Whole', 'Their whole look', 'PEDSWAP_WHOLE'),
        button('ROW_Walk', 'Their walk', 'PEDSWAP_WALK'),
        button('ROW_Height', 'Their height', 'PEDSWAP_HEIGHT', sep=False)])
    reset = look.group('Reset', [button('ROW_Reset', 'Back to my own look', 'PEDSWAP_RESET', sep=False)])
    return stack('STACK_Looks', [look.section('TXT_From', 'From'), src, note(), look.section('TXT_Wear', 'Wear'), wear,
                                 look.section('TXT_ResetS', ' '), reset,
                                 hint('TXT_LookHint', 'Pick someone nearby or choose a name from the list. '
                                      'The game may change your look or walk during missions.')], LP(), padding=0)

# ---- the A-Z list: ROWS rows over one multi-line text (app.c fills only the ROWS names shown) ----
ROWS, PT, LINE = 8, 38, 51
ROW_H = 2 * LINE                # a row = a line of text and a blank one (TEXT(0): "~n~ ~n~" between names)
LISTING = INT(0)
def on_focus(ev): return ITEM('uiFocusedScriptEventBehavior', V('Name', 'focus'), V('EventChannel', 'CELLPHONE'), V('HashParameter', event(ev)))
@app.page(2)
def peds_copy():
    rows = []
    for i in range(ROWS):
        k = [rect('RECT_Cell', color=look.CELL, lp=FILL()), rect('RECT_Hilite', color=look.HILITE, lp=FILL(), binding=focus_binding()),
             look.hair('RECT_Sep', LP(h=3, va='VALIGN_BOTTOM', m=(pt(15), 0, 0, 0)))]
        # focus: which row; Cross: pick it; Left / Right: page (only while a list is up: a row left focused on a
        # hidden page keeps its adjustable)
        on = S('BindingSet', S('LinkRequests', bool_link('BehaviorSet.Behaviors.adjust.Enabled', LISTING, 1, op='GREATER_EQUAL')))
        rows.append(panel('BTN_PedC_%d' % i, k, LP(864, ROW_H), [focusable(), on_focus('PEDSWAP_ROW%d' % i), selectable(event('PEDSWAP_CHOOSE')),
                                                                       adjustable(event('PEDSWAP_SCROLL'))], binding=on))
    col = stack('STACK_PedRows', rows, LP(864, ROW_H * ROWS, va='VALIGN_TOP'), padding=0, behaviors=[nav(None)])
    names = label('TXT_PedNames', ' ', 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', va='VALIGN_TOP', m=(pt(15), (ROW_H - LINE) // 2, 0, 0)),
                  color=look.INK, size=PT, halign='LEFT', binding=bind_text(TEXT(0)))
    lst = panel('PAN_PedList', [look.hair('RECT_Top'), col, names], LP(864, ROW_H * ROWS, ha='HALIGN_CENTER'))
    top = [look.section('TXT_Near', ' '), look.group('Near', [choice('ROW_Who', 'Someone nearby', 5, 'PEDSWAP_WHO', sep=False)]),
           look.section('TXT_Jump', ' '), look.group('Jump', [choice('ROW_Letter', 'Jump to letter', 1, 'PEDSWAP_LETTER', sep=False)])]
    return stack('STACK_Peds', top + [label('TXT_Range', ' ', 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', m=(pt(15), pt(14), 0, pt(6))),
                                                    color=look.GRAY, size=pt(13), binding=bind_text(TEXT(3))), lst], LP(), padding=0)

if __name__ == '__main__':
    phonekit_app.FB_VERSION = '0.2.9'  # app.json's minimum, independent of the SDK used to build
    app.main()
