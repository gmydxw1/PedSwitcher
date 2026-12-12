#!/usr/bin/env python3
"""PedSwitcher (formerly Characters; slug pedswap kept: FruitBasket's install records key on it): become any ped, or wear their look, from the phone (pedswap as a FruitBasket app). Pages: 0 Home,
1 Become any ped, 2 Change my look, 3 the A-Z ped list (opened from 1 or 2; Circle goes back there).
Texts (app.c render(), per page: the pages share one screen, so a page's texts are rewritten as it comes on):
  page 0: 0 playing as, 1 stands in for, 2 status line;  page 1: 4 picked ped, 2 status;
  page 2: 3 copying from, 4 picked ped, 5 someone nearby, 2 status;  page 3: 0 the rows' names, 1 the letter, 3 the range.
page 4: 0 the guard's On / Off, 1 its check, 2 status.
INT(0): 1 while the list is up (its rows' Left / Right work only then)."""
import os, sys
FB = os.environ.get('FB') or os.path.join(os.path.expanduser('~'), 'Projects/FruitBasket-hotswap')
sys.path.insert(0, os.path.join(FB, 'sdk/layout'))
from phonekit import App, look
import phonekit.app as phonekit_app
from phonekit.look import pt
from phonekit.ui import *
sys.path.insert(0, os.path.join(FB, 'apps'))
from author import ABOUT, CREDITS

app = App(name='PedSwitcher', slug='pedswap', glyph='APP_ICON_CONTACTS_SMALL', icon=os.path.join(os.path.dirname(__file__), 'icon.png'),
          about=ABOUT, credits=CREDITS, version='0.1.3', changes='Its own icon on the phone home screen (needs FruitBasket 0.2.5)',
          requires=[('FruitBasket 0.2.5 or newer', 'github.com/hadobedo/FruitBasket')],
          description='Play as another ped, or wear their look and stay yourself', **look.app_args())
app.parents = {3: 1, 5: 2}   # the lists: Circle goes back one page (3: opened from Become, 5: from Change my look)
look.use(app, {0: 'PedSwitcher', 1: 'Become a ped', 2: 'Change my look', 3: 'Peds A-Z', 4: 'Settings', 5: 'Copy from'})

def link(name, text_, n, sep=True, value=None):
    """A row that opens page n (a chevron on the right; value: TEXT(value) left of it)."""
    x = pt(15)
    k = [rect('RECT_Cell', color=look.CELL, lp=FILL()), rect('RECT_Hilite', color=look.HILITE, lp=FILL(), binding=look.focus_binding()),
         label('TXT_Cell', text_, 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_LEFT', va='VALIGN_CENTER', m=(x, 0, pt(30), 0)), color=look.INK if value is not None else look.LINK, size=pt(17)),
         label('TXT_Chev', '\u203a', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(0, 0, pt(15), 0)), color=look.GRAY, size=pt(22), halign='RIGHT')]
    if value is not None:
        k.append(label('TXT_Value', ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_RIGHT', va='VALIGN_CENTER', m=(0, 0, pt(36), 0)), color=look.GRAY, size=pt(17),
                       halign='RIGHT', binding=bind_text(TEXT(value))))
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
        link('ROW_GoLook', 'Change my look', 2),
        link('ROW_GoBecome', 'Become a ped', 1),
        button('ROW_Cleanup', 'Remove leftover peds', 'PEDSWAP_CLEANUP'),
        link('ROW_GoSettings', 'Settings', 4, sep=False)])
    status = look.group('Status', [
        live_cell('ROW_Playing', 0),                                   # "Playing as Jason"
        live_cell('ROW_Default', 3, 'PEDSWAP_DEFAULT', look.LINK, sep=False)])   # "Reset to plain Jason"
    return stack('STACK_Home', [look.section('TXT_Main', ' '), main, look.section('TXT_Status', 'Status'), status, note(),
                                hint('TXT_NormalHint', 'Reset: your real character again, with their own clothes, walk and height.')],
                 LP(), padding=0)

@app.page(1)
def become():
    g = look.group('Become', [
        link('ROW_Pick', 'Ped', 3, value=4),
        choice('ROW_Standin', 'Stands in for', 1, 'PEDSWAP_STANDIN'),
        button('ROW_Become', 'Become them', 'PEDSWAP_BECOME', sep=False)])
    return stack('STACK_Become', [look.section('TXT_Become', 'Who'), g, note(),
                                  hint('TXT_BecomeHint', 'You play as them in place of the character under Stands in for (Left / Right), with that '
                                       'character\'s phone, weapons and money. Jason or Lucia only lines and missions need the real '
                                       'character: use Change my look to stay yourself. Version 0.1: make a manual save before '
                                       'playing as a stand-in.')], LP(), padding=0)

@app.page(2)
def looks():
    src = look.group('From', [link('ROW_From', 'Copy from', 5, sep=False, value=3)])   # a ped on the list, or someone nearby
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
                                 hint('TXT_LookHint', 'You stay who you are (voice, missions). Changes stack: e.g. clothes, then walk, '
                                      'then height. Copy from: pick a ped on the list, or someone nearby.')], LP(), padding=0)

# ---- the A-Z list: ROWS rows over one multi-line text (app.c fills only the ROWS names shown) ----
ROWS, PT, LINE = 8, 38, 51
ROW_H = 2 * LINE                # a row = a line of text and a blank one (TEXT(0): "~n~ ~n~" between names)
LISTING = INT(0)
def on_focus(ev): return ITEM('uiFocusedScriptEventBehavior', V('Name', 'focus'), V('EventChannel', 'CELLPHONE'), V('HashParameter', event(ev)))
def ped_list(sfx, near):
    """The A-Z list (page 3 for Become, page 5 for Change my look: that one also offers someone nearby). sfx keeps the
    two pages' names apart; their rows post the same events."""
    rows = []
    for i in range(ROWS):
        k = [rect('RECT_Cell', color=look.CELL, lp=FILL()), rect('RECT_Hilite', color=look.HILITE, lp=FILL(), binding=focus_binding()),
             look.hair('RECT_Sep', LP(h=3, va='VALIGN_BOTTOM', m=(pt(15), 0, 0, 0)))]
        # focus: which row; Cross: pick it; Left / Right: page (only while a list is up: a row left focused on a
        # hidden page keeps its adjustable)
        on = S('BindingSet', S('LinkRequests', bool_link('BehaviorSet.Behaviors.adjust.Enabled', LISTING, 1, op='GREATER_EQUAL')))
        rows.append(panel('BTN_Ped%s_%d' % (sfx, i), k, LP(864, ROW_H), [focusable(), on_focus('PEDSWAP_ROW%d' % i), selectable(event('PEDSWAP_CHOOSE')),
                                                                       adjustable(event('PEDSWAP_SCROLL'))], binding=on))
    col = stack('STACK_PedRows' + sfx, rows, LP(864, ROW_H * ROWS, va='VALIGN_TOP'), padding=0, behaviors=[nav(None)])
    names = label('TXT_PedNames' + sfx, ' ', 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', va='VALIGN_TOP', m=(pt(15), (ROW_H - LINE) // 2, 0, 0)),
                  color=look.INK, size=PT, halign='LEFT', binding=bind_text(TEXT(0)))
    lst = panel('PAN_PedList' + sfx, [look.hair('RECT_Top'), col, names], LP(864, ROW_H * ROWS, ha='HALIGN_CENTER'))
    top = []
    if near:
        top += [look.section('TXT_Near' + sfx, ' '), look.group('Near' + sfx, [choice('ROW_Who', 'Someone nearby', 5, 'PEDSWAP_WHO', sep=False)])]
    top += [look.section('TXT_Jump' + sfx, ' '), look.group('Jump' + sfx, [choice('ROW_Letter' + sfx, 'Jump to letter', 1, 'PEDSWAP_LETTER', sep=False)])]
    return stack('STACK_Peds' + sfx, top + [label('TXT_Range' + sfx, ' ', 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', m=(pt(15), pt(14), 0, pt(6))),
                                                    color=look.GRAY, size=pt(13), binding=bind_text(TEXT(3))), lst], LP(), padding=0)

@app.page(3)
def peds():
    return ped_list('', False)

@app.page(5)
def peds_copy():
    return ped_list('C', True)

@app.page(4)
def settings():
    g = look.group('Guard', [choice('ROW_Guard', 'Autosave guard', 0, 'PEDSWAP_GUARD', sep=False)])
    check = label('TXT_GuardCheck', ' ', 'WIDGET_SUBHEADER_TEXT', LP(864 - 2 * pt(15), ha='HALIGN_LEFT', m=(pt(15), pt(8), 0, 0)), color=look.GRAY,
                  size=pt(13), binding=bind_text(TEXT(1)), wrap=True)
    return stack('STACK_Settings', [look.section('TXT_GuardS', 'Saving'), g, note(), check,
                                    hint('TXT_GuardHint', 'Only while you play as a stand-in (Become a ped): autosaves are skipped, and a save from the pause '
                                         'menu brings the real Jason or Lucia back for it, then the stand-in again. The rest of the time saving is '
                                         'untouched, and having PedSwitcher installed changes nothing. Looks (Change my look) are safe to save. '
                                         'Off: a save can store the stand-in in place of your character, which may break that save. '
                                         'Turning it off asks you to press twice.')], LP(), padding=0)

if __name__ == '__main__':
    phonekit_app.FB_VERSION = '0.2.0'  # app.json's minimum, independent of the SDK used to build
    app.main()
