// SPDX-License-Identifier: GPL-2.0-or-later
// What the pages share: the control, its tables, and how they are shown.
var SELECTED = 2, SECTION = 128, INSTALLED = 4096, HIDDEN = 65536;
function control() { return top.frames("head").document.all("Wuv3is"); }
function rows(table) {
    var from = new VBArray(table), all = [], i, j;
    for (i = 0; i <= from.ubound(1); ++i) {
        all[i] = [];
        for (j = 0; j <= from.ubound(2); ++j) all[i][j] = from.getItem(i, j);
    }
    return all;
}
function catalog() {
    var list = rows(control().GetCatalog(0, "", 0, "en", 0, 0));
    return rows(control().GetCatalog(list[0][0], "", 0, "en", 0, 0));
}
function chosen() { return rows(control().GetInstallMetrics()); }
function item(id) { return new VBArray(control().GetCatalogItem(id)).toArray(); }
function plain(text) { return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
function minutes(seconds) { return seconds < 60 ? "&lt; 1 min" : Math.floor(seconds / 60) + " min"; }
function total() {
    var all = chosen(), size = 0, time = 0, i;
    for (i = 0; i < all.length; ++i) { size += all[i][1]; time += all[i][2]; }
    return all.length ? "Total Size: " + size + " KB &nbsp; Download Time: " + minutes(time) : "No components are selected";
}
function go(page) { top.frames("page").location.href = page; }
function failed(error) {
    document.body.innerHTML = "<DIV CLASS=over>Product Updates</DIV><H1>Windows Update</H1>" +
        "The list of updates could not be read (error " + (error.number >>> 0).toString(16) + ").<P><A HREF='catalog.htm'>Try again</A>";
}
