// SPDX-License-Identifier: GPL-2.0-or-later
// The style "Memphix" for Qt 5 and 6: Qt's own "Windows" with the measures and
// colours of Windows 98 where it departs from them (tools/memphix_qt_style.py).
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
class MemphixStyle : public QProxyStyle
{
    static bool InMenu(const QStyleOption *option) { return qstyleoption_cast<const QStyleOptionMenuItem *>(option); }
public:
    MemphixStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Windows"))) {}
    using QProxyStyle::polish;
    // Qt mixes the shades of a raised edge from the face; Windows has a colour for each.
    void polish(QPalette &palette) override
    {
        QProxyStyle::polish(palette);
        // Written by tools/host_look_linux.h.
        const QSettings file(QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("memphix-qt.ini")), QSettings::IniFormat);
        const struct { const char *name; QPalette::ColorRole role; } shades[] = {
            {"light", QPalette::Light}, {"midlight", QPalette::Midlight}, {"dark", QPalette::Dark}, {"shadow", QPalette::Shadow}};
        for (const auto &shade : shades)
            if (const QColor color(file.value(QLatin1String(shade.name)).toString()); color.isValid()) palette.setColor(shade.role, color);
        if (const QColor grey(file.value(QStringLiteral("gray")).toString()); grey.isValid())
            for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) palette.setColor(QPalette::Disabled, role, grey);
    }
    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
    {
        switch (metric)
        {
        case PM_HeaderMargin: return 2;
        case PM_TabBarTabHSpace: return 14;
        case PM_MenuBarPanelWidth: return 0;
        case PM_CheckBoxLabelSpacing: case PM_RadioButtonLabelSpacing: return 5;
        case PM_ButtonDefaultIndicator: return 0;
        default: return QProxyStyle::pixelMetric(metric, option, widget);
        }
    }
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *answer) const override
    {
        if (hint == SH_EtchDisabledText && InMenu(option)) return 0;
        return QProxyStyle::styleHint(hint, option, widget, answer);
    }
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override
    {
        QSize out = QProxyStyle::sizeFromContents(type, option, size, widget);
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option); type == CT_MenuItem && item && item->menuItemType != QStyleOptionMenuItem::Separator && item->icon.isNull())
            out.setHeight(qMin(out.height(), item->fontMetrics.height() + 4));
        return out;
    }
    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override
    {
        if (element == SE_ProgressBarContents) return QProxyStyle::subElementRect(SE_ProgressBarGroove, option, widget).adjusted(2, 2, -2, -2);
        return QProxyStyle::subElementRect(element, option, widget);
    }
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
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
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option); element == CE_PushButtonBevel && button && button->state & State_HasFocus && !(qobject_cast<const QAbstractButton *>(widget) && static_cast<const QAbstractButton *>(widget)->isCheckable()))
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
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const override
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
    }
};
class MemphixStylePlugin : public QStylePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QStyleFactoryInterface_iid FILE "qt_style.json")
public:
    QStyle *create(const QString &key) override { return key.compare(QLatin1String("Memphix"), Qt::CaseInsensitive) ? nullptr : new MemphixStyle; }
};
#include "qt_style.moc"
