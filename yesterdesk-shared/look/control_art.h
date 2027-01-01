// SPDX-License-Identifier: GPL-2.0-or-later
// The check boxes and radio buttons of Windows 98, dot by dot, for the GTK theme
// (host_look_linux.h) and the Qt style (yesterdesk/qt_style.cpp). A letter is a
// colour: s shadow, d dark shadow, l light, w highlight, b inside, t the mark.
#pragma once
namespace ControlArt
{
constexpr const char *Box[13] = {
    "ssssssssssssw", "sddddddddddlw", "sdbbbbbbbbblw", "sdbbbbbbbbblw", "sdbbbbbbbbblw", "sdbbbbbbbbblw", "sdbbbbbbbbblw",
    "sdbbbbbbbbblw", "sdbbbbbbbbblw", "sdbbbbbbbbblw", "sdbbbbbbbbblw", "slllllllllllw", "wwwwwwwwwwwww"};
constexpr const char *Ring[13] = {
    ".....ssss....", "...ssddddss..", "..sddbbbbddw.", "..sdbbbbbblw.", ".sdbbbbbbbblw", ".sdbbbbbbbblw", ".sdbbbbbbbblw",
    ".sdbbbbbbbblw", "..sdbbbbbblw.", "..sllbbbbllw.", "...wwllllww..", ".....wwww....", "............."};
constexpr const char *Tick[7] = {"......t", ".....tt", "t...ttt", "tt.ttt.", "ttttt..", ".ttt...", "..t...."};
constexpr const char *Dot[4] = {".tt.", "tttt", "tttt", ".tt."};
// The dot at x, y of a button; '.' is nothing. mixed: the third state, on every other dot.
constexpr char At(bool round, bool marked, bool mixed, int x, int y)
{
    if (marked && !round && x >= 3 && x < 10 && y >= 3 && y < 10 && Tick[y - 3][x - 3] == 't') return 't';
    if (marked && round && x >= 5 && x < 9 && y >= 4 && y < 8 && Dot[y - 4][x - 5] == 't') return 't';
    const char c = (round ? Ring : Box)[y][x];
    return mixed && c == 'b' && !((x + y) & 1) ? 'w' : c;
}
// The handle of a slider: pointing down, up, nowhere, right and left. b is the face.
constexpr const char *Down[21] = {
    "wwwwwwwwwwd", "wllllllllsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd",
    "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd",
    "wlbbbbbbbsd", "wlbbbbbbbsd", ".wlbbbbbsd.", "..wlbbbsd..", "...wlbsd...", "....wsd....", ".....d....."};
constexpr const char *Up[21] = {
    ".....d.....", "....wsd....", "...wlbsd...", "..wlbbbsd..", ".wlbbbbbsd.", "wlbbbbbbbsd", "wlbbbbbbbsd",
    "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd",
    "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wsssssssssd", "ddddddddddd"};
constexpr const char *Plain[21] = {
    "wwwwwwwwwwd", "wllllllllsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd",
    "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd",
    "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wlbbbbbbbsd", "wsssssssssd", "ddddddddddd"};
constexpr const char *Right[11] = {
    "wwwwwwwwwwwwwwwwl....", "wlllllllllllllllwl...", "wlbbbbbbbbbbbbbbbwl..", "wlbbbbbbbbbbbbbbbbwl.",
    "wlbbbbbbbbbbbbbbbbbwl", "wlbbbbbbbbbbbbbbbbbsd", "wlbbbbbbbbbbbbbbbbsd.", "wlbbbbbbbbbbbbbbbsd..",
    "wlbbbbbbbbbbbbbbsd...", "wsssssssssssssssd....", "dddddddddddddddd....."};
constexpr const char *Left[11] = {
    ".....wwwwwwwwwwwwwwwd", "....wllllllllllllllsd", "...wlbbbbbbbbbbbbbbsd", "..wlbbbbbbbbbbbbbbbsd",
    ".wlbbbbbbbbbbbbbbbbsd", "dsbbbbbbbbbbbbbbbbbsd", ".dsbbbbbbbbbbbbbbbbsd", "..dsbbbbbbbbbbbbbbbsd",
    "...dsbbbbbbbbbbbbbbsd", "....dsssssssssssssssd", ".....dddddddddddddddd"};
// The dot at x, y of a handle that is `size` long across the slider (21 in
// Windows; a lower slider takes rows out of the middle). way: 0 down or right,
// 1 up or left, 2 nowhere. Held or greyed, every other dot of the face is white.
constexpr char Handle(bool upright, int way, bool checked, int size, int x, int y)
{
    const int along = upright ? y : x, across = upright ? x : y, art = across < size / 2 ? across : across + 21 - size;
    const char c = way == 2 ? Plain[art][along] : upright ? (way ? Left : Right)[along][art] : (way ? Up : Down)[art][along];
    return checked && c == 'b' && !((x + y) & 1) ? 'w' : c;
}
}
