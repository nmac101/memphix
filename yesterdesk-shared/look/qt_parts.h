// SPDX-License-Identifier: GPL-2.0-or-later
// The controls of a visual style of Windows for qt_style.cpp, of the pictures
// and the list that parts.h writes. Each function says whether it drew; what
// the style has no part for stays Qt's "Windows".
#pragma once
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QFile>
#include <QHash>
#include <QHeaderView>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QSettings>
#include <QStyleOption>
#include <QTabBar>
#include <qdrawutil.h>
class Skin
{
    struct Picture { QPixmap dots; QMargins edges; bool tile = false; QColor text; };
    QHash<QString, Picture> pictures;
public:
    static constexpr int Strip = 29; // at the left of a menu, for its marks
    QColor menuLit, menuBar;
    explicit Skin(const QSettings &file)
    {
        const QString folder = file.value(QStringLiteral("parts")).toString();
        QFile list(folder + QStringLiteral("/parts.ini"));
        if (folder.isEmpty() || !list.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        while (!list.atEnd())
        {
            const QList<QByteArray> line = list.readLine().trimmed().split('='), words = line.value(1).split(' ');
            if (words.size() != 6) continue;
            Picture part;
            const QString name = QString::fromLatin1(line[0]);
            if (!part.dots.load(folder + QLatin1Char('/') + name + QStringLiteral(".png"))) continue;
            part.edges = QMargins(words[3].toInt(), words[0].toInt(), words[1].toInt(), words[2].toInt());
            part.tile = words[4].toInt();
            if (words[5].toInt() >= 0) part.text = QColor(QRgb(words[5].toInt()));
            pictures.insert(name, part);
        }
        menuLit = QColor(file.value(QStringLiteral("menuhilight")).toString());
        menuBar = QColor(file.value(QStringLiteral("menubar")).toString());
    }
    explicit operator bool() const { return !pictures.isEmpty(); }
    static QString Name(const char *part, int state) { return QLatin1String(part) + QLatin1Char('-') + QString::number(state); }
    bool Has(const char *part, int state = 1) const { return pictures.contains(Name(part, state)); }
    QSize Size(const char *part, int state = 1) const { return pictures.value(Name(part, state)).dots.size(); }
    QColor Text(const char *part, int state) const { return pictures.value(Name(part, state)).text; }
    bool Draw(QPainter *painter, const QRect &rect, const char *part, int state) const
    {
        const auto found = pictures.constFind(Name(part, state));
        if (found == pictures.constEnd()) return false;
        if (rect.isEmpty()) return true;
        QMargins to = found->edges;
        // Lower than its edges: both give way.
        const auto fit = [](int near, int far, int room) { return near + far > room ? QPair<int, int>(near * room / (near + far), room - near * room / (near + far)) : QPair<int, int>(near, far); };
        const auto across = fit(to.left(), to.right(), rect.width()), down = fit(to.top(), to.bottom(), rect.height());
        to = QMargins(across.first, down.first, across.second, down.second);
        const Qt::TileRule rule = found->tile ? Qt::RepeatTile : Qt::StretchTile;
        qDrawBorderPixmap(painter, rect, to, found->dots, found->dots.rect(), found->edges, QTileRules(rule, rule));
        return true;
    }
    // In its own size, in the middle.
    bool Centre(QPainter *painter, const QRect &rect, const char *part, int state) const
    {
        const auto found = pictures.constFind(Name(part, state));
        if (found == pictures.constEnd()) return false;
        painter->drawPixmap(rect.left() + (rect.width() - found->dots.width()) / 2, rect.top() + (rect.height() - found->dots.height()) / 2, found->dots);
        return true;
    }
    // Windows' usual four: normal, hot, pressed, disabled.
    static int State(const QStyleOption *option, bool mine = true)
    {
        return !(option->state & QStyle::State_Enabled) ? 4 : !mine ? 1 : option->state & QStyle::State_Sunken ? 3 : option->state & QStyle::State_MouseOver ? 2 : 1;
    }
    void Field(QPainter *painter, const QRect &rect, const QStyleOption *option) const
    {
        const bool on = option->state & QStyle::State_Enabled;
        if (Has("EDIT-6")) Draw(painter, rect, "EDIT-6", !on ? 4 : option->state & QStyle::State_HasFocus ? 3 : option->state & QStyle::State_MouseOver ? 2 : 1);
        else Draw(painter, rect, "EDIT-1", on ? 1 : 4);
    }
    static bool Wants(const QWidget *widget)
    {
        return qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QComboBox *>(widget) || qobject_cast<const QAbstractSpinBox *>(widget) ||
            qobject_cast<const QAbstractSlider *>(widget) || qobject_cast<const QTabBar *>(widget) || qobject_cast<const QHeaderView *>(widget) || qobject_cast<const QLineEdit *>(widget);
    }

    bool Primitive(QStyle::PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget, const QStyle *below) const
    {
        const bool on = option->state & QStyle::State_Enabled, chosen = option->state & QStyle::State_On;
        switch (element)
        {
        case QStyle::PE_PanelButtonCommand: case QStyle::PE_FrameDefaultButton:
        {
            const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
            if (element == QStyle::PE_FrameDefaultButton) return Has("BUTTON-1");
            if (button && button->features & QStyleOptionButton::Flat && !chosen && !(option->state & QStyle::State_Sunken)) return true;
            int state = State(option);
            if (on && chosen) state = 3;
            if (state == 1 && ((button && button->features & QStyleOptionButton::DefaultButton) || option->state & QStyle::State_HasFocus)) state = 5;
            return Draw(painter, option->rect, "BUTTON-1", state);
        }
        case QStyle::PE_PanelButtonTool:
        {
            if (!(option->state & QStyle::State_AutoRaise)) return Draw(painter, option->rect, "BUTTON-1", on && chosen ? 3 : State(option));
            const int state = !on ? 4 : option->state & QStyle::State_Sunken ? 3 : chosen ? (option->state & QStyle::State_MouseOver ? 6 : 5) : option->state & QStyle::State_MouseOver ? 2 : 1;
            return Draw(painter, option->rect, "TOOLBAR-1", state);
        }
        case QStyle::PE_IndicatorCheckBox: case QStyle::PE_IndicatorRadioButton:
        {
            const bool round = element == QStyle::PE_IndicatorRadioButton;
            return Centre(painter, option->rect, round ? "BUTTON-2" : "BUTTON-3", State(option) + (option->state & QStyle::State_NoChange ? 8 : chosen ? 4 : 0));
        }
        case QStyle::PE_IndicatorItemViewItemCheck:
            return Centre(painter, option->rect, "BUTTON-3", (on ? 1 : 4) + (option->state & QStyle::State_NoChange ? 8 : chosen ? 4 : 0));
        case QStyle::PE_PanelLineEdit:
            if (const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option); frame && frame->lineWidth > 0 && Has("EDIT-1")) { Field(painter, option->rect, option); return true; }
            return false;
        case QStyle::PE_FrameLineEdit: return Has("EDIT-1");
        case QStyle::PE_Frame:
        {
            const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
            if (!frame || frame->lineWidth < 1 || !Has("EDIT-1") || !(option->state & QStyle::State_Sunken)) return false;
            painter->save();
            painter->setClipRegion(QRegion(option->rect) - option->rect.adjusted(frame->lineWidth, frame->lineWidth, -frame->lineWidth, -frame->lineWidth), Qt::IntersectClip);
            Draw(painter, option->rect, "EDIT-1", on ? 1 : 4);
            painter->restore();
            return true;
        }
        case QStyle::PE_FrameTabWidget: return Draw(painter, option->rect, "TAB-9", 1);
        case QStyle::PE_FrameTabBarBase: return Has("TAB-9");
        case QStyle::PE_FrameGroupBox: return Draw(painter, option->rect, "BUTTON-4", on ? 1 : 2);
        case QStyle::PE_IndicatorBranch:
        {
            if (!(option->state & QStyle::State_Children) || !Has("TREEVIEW-2")) return false;
            QStyleOption lines(*option);
            lines.state &= ~QStyle::State_Children;
            below->drawPrimitive(element, &lines, painter, widget);
            return Centre(painter, option->rect, "TREEVIEW-2", option->state & QStyle::State_Open ? 2 : 1);
        }
        // Only once the keyboard is used, as there.
        case QStyle::PE_FrameFocusRect: return !(option->state & QStyle::State_KeyboardFocusChange);
        case QStyle::PE_IndicatorHeaderArrow:
            if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option); header && header->sortIndicator != QStyleOptionHeader::None)
                return Centre(painter, option->rect, "HEADER-4", header->sortIndicator == QStyleOptionHeader::SortUp ? 2 : 1);
            return false;
        case QStyle::PE_PanelTipLabel:
            if (Draw(painter, option->rect, "TOOLTIP-1", 1)) return true;
            painter->fillRect(option->rect, Qt::black);
            painter->fillRect(option->rect.adjusted(1, 1, -1, -1), option->palette.toolTipBase());
            return true;
        case QStyle::PE_FrameMenu: case QStyle::PE_PanelMenu:
            if (Draw(painter, option->rect, "MENU-9", 1))
            {
                painter->save();
                painter->setClipRegion(QRegion(option->rect) - option->rect.adjusted(1, 1, -1, -1), Qt::IntersectClip);
                Draw(painter, option->rect, "MENU-10", 1);
                painter->restore();
                return true;
            }
            painter->fillRect(option->rect, option->palette.color(QPalette::Dark));
            painter->fillRect(option->rect.adjusted(1, 1, -1, -1), option->palette.base());
            return true;
        case QStyle::PE_PanelStatusBar: return Draw(painter, option->rect, "STATUS-0", 1);
        case QStyle::PE_FrameStatusBarItem: return true;
        default: return false;
        }
    }

    bool Control(QStyle::ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget, const QStyle *below) const
    {
        const bool on = option->state & QStyle::State_Enabled, lit = option->state & QStyle::State_Selected, right = option->direction == Qt::RightToLeft;
        switch (element)
        {
        case QStyle::CE_PushButtonLabel:
        {
            const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
            const QColor text = button ? Text("BUTTON-1", State(option)) : QColor();
            if (!text.isValid()) return false;
            QStyleOptionButton own(*button);
            own.palette.setColor(QPalette::ButtonText, text);
            below->drawControl(element, &own, painter, widget);
            return true;
        }
        case QStyle::CE_TabBarTabShape:
        {
            const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
            if (!tab || !Has("TAB-1")) return false;
            QRect rect = tab->rect;
            const int angle = tab->shape == QTabBar::RoundedSouth || tab->shape == QTabBar::TriangularSouth ? 180 : tab->shape == QTabBar::RoundedWest || tab->shape == QTabBar::TriangularWest ? 270
                : tab->shape == QTabBar::RoundedEast || tab->shape == QTabBar::TriangularEast ? 90 : 0;
            painter->save();
            if (angle)
            {
                // The picture is of a tab above its page.
                painter->translate(QRectF(rect).center());
                painter->rotate(angle);
                const QSize size = angle == 180 ? rect.size() : rect.size().transposed();
                painter->translate(-size.width() / 2.0, -size.height() / 2.0);
                rect = QRect(QPoint(0, 0), size);
            }
            if (lit) rect.adjust(tab->position == QStyleOptionTab::Beginning || tab->position == QStyleOptionTab::OnlyOneTab ? 0 : -2, 0, 2, 1);
            else rect.adjust(0, 2, 0, -1);
            Draw(painter, rect, "TAB-1", !on ? 4 : lit ? 3 : option->state & QStyle::State_MouseOver ? 2 : 1);
            painter->restore();
            return true;
        }
        case QStyle::CE_HeaderSection:
            return Draw(painter, option->rect, "HEADER-1", on ? qMin(3, State(option)) : 1);
        case QStyle::CE_HeaderEmptyArea: return Draw(painter, option->rect, "HEADER-1", 1);
        case QStyle::CE_ProgressBarGroove:
            return Draw(painter, option->rect, option->rect.height() > option->rect.width() ? "PROGRESS-2" : "PROGRESS-1", 1);
        case QStyle::CE_ProgressBarContents:
        {
            const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option);
            if (!bar || !Has("PROGRESS-3") || bar->maximum <= bar->minimum) return false;
            // Qt leaves 3 dots to the edge; a filled bar has one.
            const bool filled = Has("PROGRESS-5"), upright = bar->rect.height() > bar->rect.width();
            const QRect room = filled ? bar->rect.adjusted(-2, -2, 2, 2) : bar->rect;
            const int length = upright ? room.height() : room.width();
            int size = int((qint64(bar->progress) - bar->minimum) * length / (qint64(bar->maximum) - bar->minimum));
            const bool backward = !upright && right != bar->invertedAppearance;
            if (filled)
            {
                const QRect area = upright ? QRect(room.left(), room.bottom() + 1 - size, room.width(), size) : QRect(backward ? room.right() + 1 - size : room.left(), room.top(), size, room.height());
                return Draw(painter, area, upright ? "PROGRESS-6" : "PROGRESS-5", 1);
            }
            // Whole blocks, each with the gap after it; one that is long is the bar itself.
            const QSize block = Size(upright ? "PROGRESS-4" : "PROGRESS-3");
            const int step = qMax(1, upright ? block.height() : block.width());
            painter->save();
            if (step <= 16) painter->setClipRect(room, Qt::IntersectClip);
            else painter->setClipRect(upright ? QRect(room.left(), room.bottom() + 1 - size, room.width(), size) : QRect(backward ? room.right() + 1 - size : room.left(), room.top(), size, room.height()), Qt::IntersectClip);
            for (int at = 0; at < size; at += step)
                Draw(painter, upright ? QRect(room.left(), room.bottom() + 1 - at - step, room.width(), step) : QRect(backward ? room.right() + 1 - at - step : room.left() + at, room.top(), step, room.height()),
                    upright ? "PROGRESS-4" : "PROGRESS-3", 1);
            painter->restore();
            return true;
        }
        case QStyle::CE_MenuBarEmptyArea:
            if (!Draw(painter, option->rect, "MENU-7", 1)) painter->fillRect(option->rect, menuBar);
            return true;
        case QStyle::CE_MenuBarItem:
        {
            const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
            if (!item) return false;
            const bool parts = Draw(painter, option->rect, "MENU-7", 1);
            if (!parts) painter->fillRect(option->rect, lit ? menuLit : menuBar);
            else if (lit) Draw(painter, option->rect, "MENU-8", option->state & QStyle::State_Sunken ? 3 : 2);
            QPalette palette = option->palette;
            palette.setColor(QPalette::ButtonText, palette.color(on ? QPalette::Active : QPalette::Disabled, lit && !parts ? QPalette::HighlightedText : QPalette::Text));
            below->drawItemText(painter, option->rect, Qt::AlignCenter | Qt::TextDontClip | Qt::TextSingleLine | (below->styleHint(QStyle::SH_UnderlineShortcut, option, widget) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic),
                palette, true, item->text, QPalette::ButtonText);
            return true;
        }
        case QStyle::CE_MenuItem:
        {
            const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
            if (!item) return false;
            QStyleOptionMenuItem own(*item);
            own.palette.setColor(QPalette::Highlight, menuLit);
            own.palette.setBrush(QPalette::Button, QBrush(Qt::NoBrush));
            if (Has("MENU-14"))
            {
                // Its bar is a picture, behind text that stays black.
                if (item->menuItemType == QStyleOptionMenuItem::Separator) return Draw(painter, QRect(item->rect.left() + 28, item->rect.center().y() - 2, item->rect.width() - 30, Size("MENU-15").height()), "MENU-15", 1);
                Draw(painter, QRect(item->rect.left() + 25, item->rect.top(), Size("MENU-13").width(), item->rect.height()), "MENU-13", 1);
                if (lit) Draw(painter, item->rect, "MENU-14", on ? 2 : 4);
                own.palette.setColor(QPalette::HighlightedText, item->palette.color(QPalette::Text));
                own.maxIconWidth = Strip;
                own.state &= ~QStyle::State_Selected;
                if (item->checkType != QStyleOptionMenuItem::NotCheckable && item->checked)
                {
                    const QRect box(item->rect.left() + 1, item->rect.top(), 22, item->rect.height());
                    Draw(painter, box, "MENU-12", on ? 2 : 1);
                    Centre(painter, box, "MENU-11", (item->checkType == QStyleOptionMenuItem::Exclusive ? 3 : 1) + !on);
                    own.checked = false;
                }
            }
            own.state.setFlag(QStyle::State_Selected, lit && !Has("MENU-14"));
            below->drawControl(element, &own, painter, widget);
            return true;
        }
        case QStyle::CE_SizeGrip: return Draw(painter, QRect(option->rect.bottomRight() - QPoint(Size("STATUS-3").width() - 1, Size("STATUS-3").height() - 1), Size("STATUS-3")), "STATUS-3", 1);
        case QStyle::CE_ToolBar: return Has("TOOLBAR-1");
        default: return false;
        }
    }

    bool Complex(QStyle::ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget, const QStyle *style) const
    {
        const auto area = [&](QStyle::SubControl part) { return style->subControlRect(control, option, part, widget); };
        const auto state = [&](QStyle::SubControl part) { return State(option, option->activeSubControls & part); };
        const bool on = option->state & QStyle::State_Enabled;
        if (const auto *box = qstyleoption_cast<const QStyleOptionComboBox *>(option); control == QStyle::CC_ComboBox && box && Has("COMBOBOX-1"))
        {
            const QRect &rect = box->rect;
            const bool open = on && option->state & QStyle::State_On;
            const int whole = open ? 3 : State(option);
            const int wide = Size("COMBOBOX-1").width();
            if (!box->editable && Has("COMBOBOX-5"))
            {
                Draw(painter, rect, "COMBOBOX-5", whole);
                Draw(painter, QRect(rect.right() + 1 - wide, rect.top(), wide, rect.height()), "COMBOBOX-6", on ? 1 : 4);
                return true;
            }
            if (box->frame && Has("COMBOBOX-4")) Draw(painter, rect, "COMBOBOX-4", !on ? 4 : option->state & QStyle::State_HasFocus ? 3 : option->state & QStyle::State_MouseOver ? 2 : 1);
            else if (box->frame && !on)
            {
                // Grey like the window, and its edge between that and the shadow.
                const QColor face = option->palette.color(QPalette::Button), dark = option->palette.color(QPalette::Dark);
                painter->fillRect(rect, QColor((face.red() * 47 + dark.red() * 53) / 100, (face.green() * 47 + dark.green() * 53) / 100, (face.blue() * 47 + dark.blue() * 53) / 100));
                painter->fillRect(rect.adjusted(1, 1, -1, -1), face);
            }
            else if (box->frame) Draw(painter, rect, "EDIT-1", 1);
            else painter->fillRect(rect, option->palette.brush(QPalette::Base));
            if (Has("COMBOBOX-6")) Draw(painter, QRect(rect.right() + 1 - wide, rect.top(), wide, rect.height()), "COMBOBOX-6", whole);
            else Draw(painter, QRect(rect.right() - wide, rect.top() + 1, wide, rect.height() - 2), "COMBOBOX-1", whole);
            return true;
        }
        if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option); control == QStyle::CC_SpinBox && spin && Has("SPIN-1"))
        {
            if (spin->frame && spin->subControls & QStyle::SC_SpinBoxFrame) Field(painter, spin->rect, option);
            if (spin->buttonSymbols == QAbstractSpinBox::NoButtons) return true;
            const auto one = [&](QStyle::SubControl part, const char *picture, bool enabled) {
                Draw(painter, area(part), picture, enabled ? state(part) : 4);
            };
            one(QStyle::SC_SpinBoxUp, "SPIN-1", spin->stepEnabled & QAbstractSpinBox::StepUpEnabled);
            one(QStyle::SC_SpinBoxDown, "SPIN-2", spin->stepEnabled & QAbstractSpinBox::StepDownEnabled);
            return true;
        }
        if (const auto *group = qstyleoption_cast<const QStyleOptionGroupBox *>(option); control == QStyle::CC_GroupBox && group)
        {
            const QColor text = Text("BUTTON-4", on ? 1 : 2);
            if (!text.isValid() || group->textColor == text) return false;
            QStyleOptionGroupBox own(*group);
            own.textColor = text;
            style->drawComplexControl(control, &own, painter, widget);
            return true;
        }
        if (const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option); control == QStyle::CC_ScrollBar && bar && Has("SCROLLBAR-1"))
        {
            const bool upright = bar->orientation == Qt::Vertical, dead = bar->minimum == bar->maximum;
            const auto now = [&](QStyle::SubControl part) { return dead ? 4 : state(part); };
            Draw(painter, area(QStyle::SC_ScrollBarSubPage), upright ? "SCROLLBAR-7" : "SCROLLBAR-5", now(QStyle::SC_ScrollBarSubPage));
            Draw(painter, area(QStyle::SC_ScrollBarAddPage), upright ? "SCROLLBAR-6" : "SCROLLBAR-4", now(QStyle::SC_ScrollBarAddPage));
            Draw(painter, area(QStyle::SC_ScrollBarSubLine), "SCROLLBAR-1", (upright ? 0 : option->direction == Qt::RightToLeft ? 12 : 8) + now(QStyle::SC_ScrollBarSubLine));
            Draw(painter, area(QStyle::SC_ScrollBarAddLine), "SCROLLBAR-1", (upright ? 4 : option->direction == Qt::RightToLeft ? 8 : 12) + now(QStyle::SC_ScrollBarAddLine));
            if (const QRect handle = area(QStyle::SC_ScrollBarSlider); !dead)
            {
                Draw(painter, handle, upright ? "SCROLLBAR-3" : "SCROLLBAR-2", now(QStyle::SC_ScrollBarSlider));
                if ((upright ? handle.height() : handle.width()) >= 17) Centre(painter, handle, upright ? "SCROLLBAR-9" : "SCROLLBAR-8", 1);
            }
            else Draw(painter, area(QStyle::SC_ScrollBarGroove), upright ? "SCROLLBAR-6" : "SCROLLBAR-4", 4);
            return true;
        }
        return false;
    }
};
