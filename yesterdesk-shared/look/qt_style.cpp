// SPDX-License-Identifier: GPL-2.0-or-later
// The style "YesterDesk" for Qt 5 and 6: Qt's own "Windows" with the measures and
// colours of Windows 98 where it departs from them (qt_style.py).
#include "control_art.h"
#include "qt_parts.h"
#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QMenu>
#include <QPainter>
#include <QProxyStyle>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStyleOption>
#include <QStylePlugin>
class YesterDeskStyle : public QProxyStyle
{
    // The room for tick marks above or left of the handle of a slider, or on its other side.
    static int Ticks(const QStyleOption *option, bool above)
    {
        const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
        return slider && slider->tickPosition & (above ? QSlider::TicksAbove : QSlider::TicksBelow) ? 5 : 0;
    }
    static int Across(const QStyleOption *option)
    {
        const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
        return !slider ? 23 : slider->orientation == Qt::Vertical ? slider->rect.width() : slider->rect.height();
    }
    static void Dots(QPainter *painter, const QRect &r, const QColor &colour)
    {
        for (int x = r.left(); x <= r.right(); ++x)
            for (const int y : {r.top(), r.bottom()}) if (!((x + y) & 1)) painter->fillRect(x, y, 1, 1, colour);
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (const int x : {r.left(), r.right()}) if (!((x + y) & 1)) painter->fillRect(x, y, 1, 1, colour);
    }
    Skin skin{Shades()}; // of a visual style of Windows, if there is one
    // Written by look.h.
    static QSettings &Shades()
    {
        static QSettings file(QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("yesterdesk-qt.ini")), QSettings::IniFormat);
        return file;
    }
    // A visual style shows the focus only once the keyboard is used.
    bool Quiet(const QStyleOption *option) const { return skin && !(option->state & State_KeyboardFocusChange); }
    mutable bool bullet = false; // the menu item that is drawn is one of several
    static bool InMenu(const QStyleOption *option) { return qstyleoption_cast<const QStyleOptionMenuItem *>(option); }
public:
    YesterDeskStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Windows"))) {}
    using QProxyStyle::polish;
    // Qt mixes the shades of a raised edge from the face; Windows has a colour for each.
    void polish(QPalette &palette) override
    {
        QProxyStyle::polish(palette);
        const QSettings &file = Shades();
        const struct { const char *name; QPalette::ColorRole role; } shades[] = {
            {"light", QPalette::Light}, {"midlight", QPalette::Midlight}, {"dark", QPalette::Dark}, {"shadow", QPalette::Shadow}};
        for (const auto &shade : shades)
            if (const QColor color(file.value(QLatin1String(shade.name)).toString()); color.isValid()) palette.setColor(shade.role, color);
        if (const QColor grey(file.value(QStringLiteral("gray")).toString()); grey.isValid())
            for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) palette.setColor(QPalette::Disabled, role, grey);
    }
    void polish(QWidget *widget) override
    {
        QProxyStyle::polish(widget);
        if (skin && Skin::Wants(widget)) widget->setAttribute(Qt::WA_Hover);
        if (const QColor text = skin.Text("TOOLTIP-1", 1); text.isValid() && widget->inherits("QTipLabel"))
        {
            QPalette palette = widget->palette();
            palette.setColor(QPalette::ToolTipText, text); palette.setColor(QPalette::WindowText, text);
            widget->setPalette(palette);
        }
    }
    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
    {
        if (skin) switch (metric)
        {
        case PM_ButtonShiftHorizontal: case PM_ButtonShiftVertical: return 0;
        case PM_HeaderMargin: return 3;
        case PM_ToolTipLabelFrameWidth: return skin.Has("TOOLTIP-1") ? 4 : 2;
        case PM_ScrollBarExtent: return skin.Has("SCROLLBAR-1") ? skin.Size("SCROLLBAR-1").width() : 17;
        case PM_TabBarTabHSpace: return 12;
        case PM_TabBarTabOverlap: return 0;
        case PM_TabBarBaseOverlap: return 1;
        default: break;
        }
        switch (metric)
        {
        case PM_HeaderMargin: return 2;
        case PM_TabBarTabHSpace: return 14;
        case PM_MenuBarPanelWidth: return 0;
        case PM_CheckBoxLabelSpacing: return 6;
        case PM_RadioButtonLabelSpacing: return 5;
        case PM_SliderLength: return 11;
        case PM_SliderThickness: return 23;
        case PM_SliderControlThickness: return qMin(21, Across(option) - Ticks(option, true) - Ticks(option, false));
        case PM_SliderTickmarkOffset:
        {
            const int above = Ticks(option, true), room = Across(option) - above - Ticks(option, false);
            return above + qMax(0, (room - 21) / 2);
        }
        case PM_IndicatorWidth: case PM_IndicatorHeight: case PM_ExclusiveIndicatorWidth: case PM_ExclusiveIndicatorHeight: return 13;
        case PM_ButtonDefaultIndicator: return 0;
        default: return QProxyStyle::pixelMetric(metric, option, widget);
        }
    }
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *answer) const override
    {
        if (hint == SH_EtchDisabledText && (skin || InMenu(option))) return 0;
        return QProxyStyle::styleHint(hint, option, widget, answer);
    }
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override
    {
        QSize out = QProxyStyle::sizeFromContents(type, option, size, widget);
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option); type == CT_MenuItem && item && item->menuItemType != QStyleOptionMenuItem::Separator && item->icon.isNull())
            out.setHeight(qMin(out.height(), item->fontMetrics.height() + 4));
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option); type == CT_MenuItem && item && skin.Has("MENU-14"))
            out = item->menuItemType == QStyleOptionMenuItem::Separator ? QSize(out.width(), 7) : QSize(out.width() + Skin::Strip - qMax(12, item->maxIconWidth), qMax(out.height(), 22));
        return out;
    }
    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override
    {
        if (element == SE_ProgressBarContents) return QProxyStyle::subElementRect(SE_ProgressBarGroove, option, widget).adjusted(2, 2, -2, -2);
        return QProxyStyle::subElementRect(element, option, widget);
    }
    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl part, const QWidget *widget) const override
    {
        const QRect &r = option->rect;
        if (control == CC_SpinBox && skin && (part == SC_SpinBoxUp || part == SC_SpinBoxDown))
        {
            const int wide = skin.Size("SPIN-1").width(), half = r.height() / 2;
            return visualRect(option->direction, r, part == SC_SpinBoxUp ? QRect(r.right() - wide, r.top() + 1, wide, half - 1) : QRect(r.right() - wide, r.top() + half, wide, r.height() - half - 1));
        }
        return QProxyStyle::subControlRect(control, option, part, widget);
    }
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const override
    {
        if (skin && skin.Complex(control, option, painter, widget, proxy())) return;
        const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (control != CC_Slider || !slider)
        {
            if (const auto *box = qstyleoption_cast<const QStyleOptionComboBox *>(option); control == CC_ComboBox && box && !box->editable && box->state & State_Enabled)
            {
                // White as the field of the others; Qt fills this one like a button.
                QStyleOptionComboBox field(*box);
                field.subControls &= ~SC_ComboBoxArrow;
                field.palette.setBrush(QPalette::Button, QApplication::palette().brush(QPalette::Active, QPalette::Base));
                QProxyStyle::drawComplexControl(control, &field, painter, widget);
                field = *box; field.subControls = SC_ComboBoxArrow;
                QProxyStyle::drawComplexControl(control, &field, painter, widget);
                return;
            }
            QProxyStyle::drawComplexControl(control, option, painter, widget);
            return;
        }
        const bool upright = slider->orientation == Qt::Vertical, above = Ticks(slider, true), below = Ticks(slider, false);
        const auto of = [&](QPalette::ColorRole role) { return slider->palette.color(QPalette::Active, role); };
        const QRect handle = proxy()->subControlRect(CC_Slider, slider, SC_SliderHandle, widget);
        const int size = upright ? handle.width() : handle.height(), top = upright ? handle.left() : handle.top();
        const int from = upright ? slider->rect.top() : slider->rect.left(), length = upright ? slider->rect.height() : slider->rect.width();
        const int way = above == below ? 2 : above ? 1 : 0;
        const auto fill = [&](int along, int across, int wide, int high, const QColor &colour) {
            painter->fillRect(upright ? QRect(across, along, high, wide) : QRect(along, across, wide, high), colour);
        };
        if (slider->subControls & SC_SliderGroove)
        {
            const int y = top + (size * (way == 1 ? 10 : way ? 8 : 7) + 10) / 21;
            if (skin.Draw(painter, upright ? QRect(y, from, 4, length) : QRect(from, y, length, 4), upright ? "TRACKBAR-2" : "TRACKBAR-1", 1)) {}
            else {
            fill(from, y, length, 4, of(QPalette::Light));
            fill(from, y, length - 1, 1, of(QPalette::Dark)); fill(from, y, 1, 3, of(QPalette::Dark));
            fill(from + 1, y + 1, length - 3, 1, of(QPalette::Shadow));
            fill(from + 1, y + 2, length - 2, 1, of(QPalette::Midlight)); fill(from + length - 2, y + 1, 1, 1, of(QPalette::Midlight));
            }
        }
        if (slider->subControls & SC_SliderTickmarks && (above || below))
        {
            const int room = length - 11;
            int step = slider->tickInterval;
            if (step <= 0) step = sliderPositionFromValue(slider->minimum, slider->maximum, slider->minimum + slider->singleStep, room) < 3 ? slider->pageStep : slider->singleStep;
            for (qint64 value = slider->minimum; value <= slider->maximum; value += qMax(1, step))
            {
                const int at = from + 5 + sliderPositionFromValue(slider->minimum, slider->maximum, int(value), room, slider->upsideDown);
                const int high = value == slider->minimum || value == slider->maximum ? 4 : 3;
                const QColor colour = of(skin ? QPalette::Dark : QPalette::ButtonText);
                if (above) fill(at, top - 1 - high, 1, high, colour);
                if (below) fill(at, top + size + 1, 1, high, colour);
            }
        }
        if (slider->subControls & SC_SliderHandle && size > 3)
        {
            const char *const thumbs[] = {"TRACKBAR-4", "TRACKBAR-5", "TRACKBAR-3", "TRACKBAR-8", "TRACKBAR-7", "TRACKBAR-6"};
            const int now = Skin::State(slider, slider->activeSubControls & SC_SliderHandle);
            if (skin.Draw(painter, handle, thumbs[way + (upright ? 3 : 0)], now == 4 ? 5 : now)) return;
            const bool checked = !(slider->state & State_Enabled) || (slider->state & State_Sunken && slider->activeSubControls & SC_SliderHandle);
            for (int y = 0; y < handle.height(); ++y)
                for (int x = 0; x < handle.width(); ++x)
                {
                    const char c = ControlArt::Handle(upright, way, checked, size, x, y);
                    if (c != '.')
                        painter->fillRect(handle.left() + x, handle.top() + y, 1, 1, of(c == 'w' ? QPalette::Light : c == 'l' ? QPalette::Midlight : c == 's' ? QPalette::Dark : c == 'd' ? QPalette::Shadow : QPalette::Button));
                }
        }
        if (slider->state & State_HasFocus && !Quiet(slider)) Dots(painter, slider->rect, of(QPalette::WindowText));
    }
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        if (skin && skin.Primitive(element, option, painter, widget, baseStyle())) return;
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option); element == PE_PanelButtonCommand && button && button->state & State_Sunken && button->features & QStyleOptionButton::DefaultButton)
        {
            // Qt draws a default button that is held down flat; Windows sinks it as any other.
            QStyleOptionButton plain(*button);
            plain.features &= ~QStyleOptionButton::DefaultButton;
            QProxyStyle::drawPrimitive(element, &plain, painter, widget);
            return;
        }
        const bool round = element == PE_IndicatorRadioButton, on = option->state & State_Enabled;
        const auto of = [&](QPalette::ColorRole role) { return option->palette.color(QPalette::Active, role); };
        const QColor grey = option->palette.color(QPalette::Disabled, QPalette::Text);
        const auto spot = [&](const QPoint &at, const QColor &colour) { painter->fillRect(QRect(at, QSize(1, 1)), colour); };
        if (round || element == PE_IndicatorCheckBox)
        {
            const bool mixed = option->state & State_NoChange, held = option->state & State_Sunken;
            const QPoint from = option->rect.topLeft() + QPoint((option->rect.width() - 13) / 2, (option->rect.height() - 13) / 2);
            for (int y = 0; y < 13; ++y)
                for (int x = 0; x < 13; ++x)
                    switch (ControlArt::At(round, mixed || option->state & State_On, mixed && on && !held, x, y))
                    {
                    case 's': spot(from + QPoint(x, y), of(QPalette::Dark)); break;
                    case 'd': spot(from + QPoint(x, y), of(QPalette::Shadow)); break;
                    case 'l': spot(from + QPoint(x, y), of(QPalette::Midlight)); break;
                    case 'w': spot(from + QPoint(x, y), of(QPalette::Light)); break;
                    case 'b': spot(from + QPoint(x, y), of(!on || held || mixed ? QPalette::Button : QPalette::Base)); break;
                    case 't': spot(from + QPoint(x, y), !on || mixed ? of(QPalette::Dark) : of(QPalette::Text)); break;
                    }
            return;
        }
        if (element == PE_IndicatorMenuCheckMark)
        {
            const QColor colour = !on ? grey : of(option->state & State_On ? QPalette::HighlightedText : QPalette::Text);
            const int size = bullet ? 4 : 7;
            const QPoint from = option->rect.topLeft() + QPoint((option->rect.width() - size) / 2, (option->rect.height() - size) / 2);
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                    if ((bullet ? ControlArt::Dot : ControlArt::Tick)[y][x] == 't') spot(from + QPoint(x, y), colour);
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option); button && (element == CE_CheckBox || element == CE_RadioButton))
        {
            const bool round = element == CE_RadioButton;
            QStyleOptionButton part(*button);
            part.rect = subElementRect(round ? SE_RadioButtonIndicator : SE_CheckBoxIndicator, button, widget);
            proxy()->drawPrimitive(round ? PE_IndicatorRadioButton : PE_IndicatorCheckBox, &part, painter, widget);
            part.rect = subElementRect(round ? SE_RadioButtonContents : SE_CheckBoxContents, button, widget).translated(0, -1);
            proxy()->drawControl(round ? CE_RadioButtonLabel : CE_CheckBoxLabel, &part, painter, widget);
            if (button->state & State_HasFocus && !Quiet(button) && !button->text.isEmpty())
                Dots(painter, subElementRect(round ? SE_RadioButtonFocusRect : SE_CheckBoxFocusRect, button, widget).adjusted(2, 0, -2, 0), button->palette.color(QPalette::Active, QPalette::WindowText));
            return;
        }
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option); skin && element == CE_MenuItem && item) bullet = item->checkType == QStyleOptionMenuItem::Exclusive;
        if (skin && skin.Control(element, option, painter, widget, baseStyle())) return;
        const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option);
        if (element == CE_ProgressBarContents && bar && bar->maximum > bar->minimum)
        {
            // Whole blocks of 8 dots, 2 apart, a dot from the edge.
            const QRect &area = bar->rect;
            const bool upright = area.height() > area.width();
            const int length = upright ? area.height() : area.width();
            const int blocks = int((qint64(bar->progress) - bar->minimum) * length / (qint64(bar->maximum) - bar->minimum) + 9) / 10;
            const bool backward = !upright && (bar->direction == Qt::RightToLeft) != bar->invertedAppearance;
            for (int at = 0, i = 0; i < blocks && at < length; ++i, at += 10)
            {
                const int size = qMin(8, length - at);
                if (upright) painter->fillRect(area.left(), area.bottom() + 1 - at - size, area.width(), size, bar->palette.highlight());
                else painter->fillRect(backward ? area.right() + 1 - at - size : area.left() + at, area.top(), size, area.height(), bar->palette.highlight());
            }
            return;
        }
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option); element == CE_PushButtonBevel && !skin && button && button->state & State_HasFocus && !(qobject_cast<const QAbstractButton *>(widget) && static_cast<const QAbstractButton *>(widget)->isCheckable()))
        {
            // The button that Enter presses has a black frame around it; one that stays down has none.
            QStyleOptionButton inner(*button);
            inner.rect.adjust(1, 1, -1, -1);
            QProxyStyle::drawControl(element, &inner, painter, widget);
            painter->save();
            painter->setPen(button->palette.shadow().color());
            painter->drawRect(button->rect.adjusted(0, 0, -1, -1));
            painter->restore();
            return;
        }
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option); element == CE_MenuItem && item) bullet = item->checkType == QStyleOptionMenuItem::Exclusive;
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option); element == CE_MenuItem && item && !(item->state & State_Enabled) && item->menuItemType != QStyleOptionMenuItem::Separator)
        {
            // Under the mouse a greyed item has the bar of the others, and its text and marks stay grey, without an edge.
            QStyleOptionMenuItem grey(*item);
            const QColor text = item->palette.color(QPalette::Disabled, QPalette::Text), bar = item->palette.color(QPalette::Active, QPalette::Highlight);
            const bool lit = item->state & State_Selected;
            grey.palette.setColor(QPalette::Disabled, QPalette::Highlight, bar);
            grey.palette.setColor(QPalette::Disabled, QPalette::HighlightedText, lit ? text : item->palette.color(QPalette::Disabled, QPalette::Button));
            grey.palette.setColor(QPalette::Disabled, QPalette::Light, lit ? bar : item->palette.color(QPalette::Disabled, QPalette::Button));
            for (const auto role : {QPalette::Mid, QPalette::Dark}) grey.palette.setColor(QPalette::Disabled, role, text);
            QProxyStyle::drawControl(element, &grey, painter, widget);
            return;
        }
        if (element == CE_MenuBarEmptyArea) { painter->fillRect(option->rect, option->palette.window()); return; } // without a line below
        QProxyStyle::drawControl(element, option, painter, widget);
    }
};
class YesterDeskStylePlugin : public QStylePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QStyleFactoryInterface_iid FILE "qt_style.json")
public:
    QStyle *create(const QString &key) override { return key.compare(QLatin1String("YesterDesk"), Qt::CaseInsensitive) ? nullptr : new YesterDeskStyle; }
};
#include "qt_style.moc"
