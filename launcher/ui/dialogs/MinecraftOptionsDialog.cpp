// SPDX-License-Identifier: GPL-3.0-only
#include "MinecraftOptionsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFocusEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include "DesktopServices.h"

namespace {
QString translated(const char* source) { return QCoreApplication::translate("MinecraftOptionsDialog", source); }

class KeyButton final : public QPushButton {
public:
    KeyButton(const QString& value, QWidget* parent) : QPushButton(parent), m_value(value) {
        setAutoDefault(false);
        setMinimumWidth(175);
        refresh();
        connect(this, &QPushButton::clicked, this, [this] { m_waiting = true; setText(translated("Press a key or mouse button…")); setFocus(); });
    }
    QString value() const { return m_value; }
    void clearBinding() { assign("key.keyboard.unknown"); }
    std::function<void()> changed;
protected:
    bool event(QEvent* event) override {
        if (m_waiting && event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
        if (m_waiting && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Tab) {
            keyPressEvent(static_cast<QKeyEvent*>(event)); return true;
        }
        return QPushButton::event(event);
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (!m_waiting) { QPushButton::keyPressEvent(event); return; }
        if (event->key() == Qt::Key_Escape) { m_waiting = false; refresh(); return; }
        QString name;
        const auto key = event->key();
        if (key >= Qt::Key_A && key <= Qt::Key_Z) name = QChar(ushort('a' + key - Qt::Key_A));
        else if (key >= Qt::Key_0 && key <= Qt::Key_9) name = QChar(ushort('0' + key - Qt::Key_0));
        else if (key >= Qt::Key_F1 && key <= Qt::Key_F25) name = "f" + QString::number(key - Qt::Key_F1 + 1);
        else {
            static const QMap<int, QString> names{
                { Qt::Key_Space, "space" }, { Qt::Key_Tab, "tab" }, { Qt::Key_Return, "enter" }, { Qt::Key_Enter, "enter" },
                { Qt::Key_Shift, "left.shift" }, { Qt::Key_Control, "left.control" }, { Qt::Key_Alt, "left.alt" },
                { Qt::Key_Meta, "left.win" }, { Qt::Key_Up, "up" }, { Qt::Key_Down, "down" }, { Qt::Key_Left, "left" },
                { Qt::Key_Right, "right" }, { Qt::Key_Insert, "insert" }, { Qt::Key_Delete, "delete" },
                { Qt::Key_Home, "home" }, { Qt::Key_End, "end" }, { Qt::Key_PageUp, "page.up" }, { Qt::Key_PageDown, "page.down" },
                { Qt::Key_Backspace, "backspace" }, { Qt::Key_CapsLock, "caps.lock" }, { Qt::Key_Minus, "minus" },
                { Qt::Key_Equal, "equal" }, { Qt::Key_BracketLeft, "left.bracket" }, { Qt::Key_BracketRight, "right.bracket" },
                { Qt::Key_Semicolon, "semicolon" }, { Qt::Key_Apostrophe, "apostrophe" }, { Qt::Key_Comma, "comma" },
                { Qt::Key_Period, "period" }, { Qt::Key_Slash, "slash" }, { Qt::Key_Backslash, "backslash" }, { Qt::Key_QuoteLeft, "grave.accent" }
            };
            name = names.value(key);
        }
        // Windows scan codes are independent of the user's current keyboard layout.
        // The editor otherwise keeps listening rather than assigning an invalid key.
#ifdef Q_OS_WIN
        if (name.isEmpty() || key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt) {
            static const QMap<quint32, QString> letters{
                { 16, "q" }, { 17, "w" }, { 18, "e" }, { 19, "r" }, { 20, "t" }, { 21, "y" }, { 22, "u" },
                { 23, "i" }, { 24, "o" }, { 25, "p" }, { 30, "a" }, { 31, "s" }, { 32, "d" }, { 33, "f" },
                { 34, "g" }, { 35, "h" }, { 36, "j" }, { 37, "k" }, { 38, "l" }, { 44, "z" }, { 45, "x" },
                { 46, "c" }, { 47, "v" }, { 48, "b" }, { 49, "n" }, { 50, "m" }, { 54, "right.shift" },
                { 285, "right.control" }, { 312, "right.alt" }
            };
            name = letters.value(event->nativeScanCode(), name);
        }
#endif
        if (!name.isEmpty()) assign("key.keyboard." + name);
        event->accept();
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (!m_waiting) { QPushButton::mousePressEvent(event); return; }
        QString name;
        switch (event->button()) {
            case Qt::LeftButton: name = "left"; break;
            case Qt::RightButton: name = "right"; break;
            case Qt::MiddleButton: name = "middle"; break;
            case Qt::BackButton: name = "4"; break;
            case Qt::ForwardButton: name = "5"; break;
            default: return;
        }
        assign("key.mouse." + name);
        event->accept();
    }
    void focusOutEvent(QFocusEvent* event) override { m_waiting = false; refresh(); QPushButton::focusOutEvent(event); }
private:
    QString m_value;
    bool m_waiting = false;
    void refresh() {
        setText(m_value.mid(m_value.startsWith("key.mouse.") ? 4 : 13).toUpper());
        setToolTip(translated("Click and press a key. Escape cancels. To unbind, use the clear button.") + '\n' + m_value);
    }
    void assign(const QString& value) { m_waiting = false; m_value = value; refresh(); if (changed) changed(); }
};
}

MinecraftOptionsDialog::MinecraftOptionsDialog(const GameOptions::Profile& profile, QWidget* parent) : QDialog(parent)
{
    using namespace GameOptions;
    setObjectName("minecraftOptionsDialog");
    setWindowTitle(tr("Minecraft settings"));
    resize(780, 650);
    setMinimumSize(560, 420);
    auto* layout = new QVBoxLayout(this);
    m_enabled = new QCheckBox(tr("Apply common settings before launching any instance"), this);
    m_enabled->setObjectName("commonMinecraftEnabled");
    m_enabled->setChecked(profile.enabled);
    layout->addWidget(m_enabled);
    auto* hint = new QLabel(tr("Checked options are shared. Unchecked options stay individual. Changes also apply to existing instances on their next launch, never to a running game."), this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* stack = new QStackedWidget(this);
    stack->setObjectName("minecraftOptionsSections");
    layout->addWidget(stack, 1);
    auto* menu = new QWidget(stack);
    auto* menuLayout = new QVBoxLayout(menu);
    auto* title = new QLabel(tr("Options"), menu);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-size: 20px; font-weight: bold; padding: 10px;");
    menuLayout->addWidget(title);
    auto* grid = new QGridLayout;
    grid->setSpacing(12);
    menuLayout->addLayout(grid);
    menuLayout->addStretch();
    auto* note = new QLabel(tr("Vanilla client settings only. Mod menus, server/world difficulty and account privacy require Minecraft itself. Version-specific options are converted or skipped safely."), menu);
    note->setWordWrap(true);
    menuLayout->addWidget(note);
    stack->addWidget(menu);
    int sectionIndex = 0;
    for (const auto& section : sections()) {
        auto* button = new QPushButton(translated(section.title) + QStringLiteral("…"), menu);
        button->setObjectName("minecraftSection_" + section.id);
        button->setAutoDefault(false);
        button->setMinimumHeight(40);
        grid->addWidget(button, sectionIndex / 2, sectionIndex % 2);
        ++sectionIndex;
        auto* page = new QWidget(stack);
        page->setObjectName("minecraftPage_" + section.id);
        auto* pageLayout = new QVBoxLayout(page);
        auto* header = new QHBoxLayout;
        auto* back = new QPushButton(tr("Back"), page);
        back->setAutoDefault(false);
        back->setObjectName("minecraftBack_" + section.id);
        header->addWidget(back);
        auto* heading = new QLabel(translated(section.title), page);
        heading->setAlignment(Qt::AlignCenter);
        header->addWidget(heading, 1);
        pageLayout->addLayout(header);
        auto* scroll = new QScrollArea(page);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* form = new QWidget(scroll);
        auto* rows = new QFormLayout(form);
        rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        rows->setRowWrapPolicy(QFormLayout::WrapLongRows);
        if (section.id == "packs" || section.id == "language" || section.id == "controls") {
            auto* explanation = new QLabel(section.id == "packs" ? tr("Names of packs already present in each instance's resourcepacks folder. Missing packs are skipped; files are not downloaded or copied. An empty checked list disables optional packs.") :
                section.id == "language" ? tr("An explicitly shared game language takes priority over matching the launcher language.") :
                tr("Click a binding, then press a key or mouse button. Duplicate bindings are allowed, as in Minecraft."), form);
            explanation->setWordWrap(true);
            rows->addRow(explanation);
        }
        for (const auto& option : catalog()) {
            if (option.section != section.id) continue;
            const auto value = profile.values.value(option.key, option.initial);
            auto* row = new QWidget(form);
            auto* horizontal = new QHBoxLayout(row);
            horizontal->setContentsMargins(0, 0, 0, 0);
            auto* common = new QCheckBox(tr("Shared"), row);
            // In an AMOLED theme an empty unchecked indicator can disappear.
            // Keep both a readable caption and a visible, palette-aware outline.
            common->setStyleSheet("QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid palette(mid); border-radius: 2px; }");
            common->setObjectName("manage_" + option.key);
            common->setChecked(profile.values.contains(option.key));
            common->setToolTip(tr("Use this value for all instances"));
            common->setAccessibleName(translated(option.label) + ": " + common->toolTip());
            horizontal->addWidget(common);
            QWidget* control = nullptr;
            std::function<QString()> read;
            const auto changed = [common] { common->setChecked(true); };
            switch (option.kind) {
                case Kind::Boolean: {
                    auto* box = new QComboBox(row);
                    box->addItem(tr("Off"), "false"); box->addItem(tr("On"), "true");
                    box->setCurrentIndex(value == "true" ? 1 : 0);
                    read = [box] { return box->currentData().toString(); };
                    connect(box, &QComboBox::currentIndexChanged, row, changed);
                    control = box;
                    break;
                }
                case Kind::Choice: {
                    auto* box = new QComboBox(row);
                    for (const auto& choice : option.choices) box->addItem(translated(choice.label), choice.value);
                    box->setCurrentIndex(qMax(0, box->findData(value)));
                    read = [box] { return box->currentData().toString(); };
                    connect(box, &QComboBox::currentIndexChanged, row, changed);
                    control = box;
                    break;
                }
                case Kind::Integer:
                case Kind::Fov: {
                    auto* spin = new QSpinBox(row);
                    spin->setRange(option.minimum, option.maximum);
                    spin->setValue(value.toInt());
                    read = [spin] { return QString::number(spin->value()); };
                    connect(spin, &QSpinBox::valueChanged, row, changed);
                    control = spin;
                    break;
                }
                case Kind::Decimal: {
                    if (option.minimum == 0 && option.maximum == 1) {
                        auto* holder = new QWidget(row);
                        auto* bar = new QHBoxLayout(holder); bar->setContentsMargins(0, 0, 0, 0);
                        auto* slider = new QSlider(Qt::Horizontal, holder);
                        slider->setObjectName("option_" + option.key);
                        slider->setRange(0, 100); slider->setValue(qRound(value.toDouble() * 100));
                        auto* percent = new QLabel(QString::number(slider->value()) + '%', holder);
                        percent->setMinimumWidth(42);
                        bar->addWidget(slider, 1); bar->addWidget(percent);
                        connect(slider, &QSlider::valueChanged, row, [percent, changed](int number) { percent->setText(QString::number(number) + '%'); changed(); });
                        read = [slider] { return QString::number(slider->value() / 100.0, 'g', 12); };
                        control = holder;
                    } else {
                        auto* spin = new QDoubleSpinBox(row);
                        spin->setRange(option.minimum, option.maximum); spin->setDecimals(2); spin->setSingleStep(0.05);
                        spin->setValue(value.toDouble());
                        read = [spin] { return QString::number(spin->value(), 'g', 12); };
                        connect(spin, &QDoubleSpinBox::valueChanged, row, changed);
                        control = spin;
                    }
                    break;
                }
                case Kind::Key: {
                    auto* binding = new KeyButton(value, row);
                    binding->changed = changed;
                    auto* clear = new QPushButton(tr("Clear"), row);
                    clear->setAutoDefault(false);
                    clear->setObjectName("clear_" + option.key);
                    horizontal->addWidget(clear);
                    connect(clear, &QPushButton::clicked, row, [binding, changed] {
                        binding->clearBinding(); changed();
                    });
                    read = [binding] { return binding->value(); };
                    control = binding;
                    break;
                }
                case Kind::Language: {
                    auto* box = new QComboBox(row);
                    box->setEditable(true);
                    box->addItem("English (US)", "en_us"); box->addItem("Русский", "ru_ru"); box->addItem("Українська", "uk_ua");
                    box->addItem("Deutsch", "de_de"); box->addItem("Español (España)", "es_es"); box->addItem("Français", "fr_fr");
                    const auto index = box->findData(value);
                    if (index >= 0) box->setCurrentIndex(index); else box->setEditText(value);
                    box->setToolTip("en_us, ru_ru, uk_ua, pt_br, zh_cn…");
                    read = [box] { return box->currentText() == box->itemText(box->currentIndex()) ? box->currentData().toString() : box->currentText().trimmed().toLower(); };
                    connect(box, &QComboBox::currentTextChanged, row, changed);
                    control = box;
                    break;
                }
                case Kind::Packs: {
                    auto* edit = new QPlainTextEdit(row);
                    QStringList names;
                    for (const auto& entry : QJsonDocument::fromJson(value.toUtf8()).array()) names.append(entry.toString());
                    edit->setPlainText(names.join('\n'));
                    edit->setPlaceholderText("Example.zip\nAnother pack");
                    edit->setMaximumHeight(180);
                    read = [edit] {
                        QJsonArray array;
                        for (const auto& line : edit->toPlainText().split('\n')) if (!line.trimmed().isEmpty()) array.append(line.trimmed());
                        return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
                    };
                    connect(edit, &QPlainTextEdit::textChanged, row, changed);
                    control = edit;
                    break;
                }
            }
            if (control->objectName().isEmpty()) control->setObjectName("option_" + option.key);
            control->setToolTip(control->toolTip() + "\noptions.txt: " + option.key);
            horizontal->addWidget(control, 1);
            auto label = translated(option.label);
            if (option.key.startsWith("key_key.hotbar.")) label += ' ' + option.key.section('.', -1);
            auto* caption = new QLabel(label, form); caption->setBuddy(control); caption->setWordWrap(true);
            rows->addRow(caption, row);
            m_fields.append({ option.key, common, read });
        }
        scroll->setWidget(form);
        pageLayout->addWidget(scroll, 1);
        const auto index = stack->addWidget(page);
        connect(button, &QPushButton::clicked, this, [stack, index] { stack->setCurrentIndex(index); });
        connect(back, &QPushButton::clicked, this, [stack] { stack->setCurrentIndex(0); });
    }
    auto* credits = new QPushButton(tr("Credits & attribution"), menu);
    credits->setAutoDefault(false);
    credits->setMinimumHeight(40);
    grid->addWidget(credits, sectionIndex / 2, sectionIndex % 2);
    connect(credits, &QPushButton::clicked, this, [this] {
        QMessageBox box(QMessageBox::Information, tr("Credits & attribution"),
            tr("Minecraft is developed by Mojang Studios. This is an independent Lumen settings editor, not the running game's menu. Game credits and licenses are available inside Minecraft."), QMessageBox::Ok, this);
        auto* link = box.addButton(tr("Minecraft credits website"), QMessageBox::ActionRole);
        connect(link, &QPushButton::clicked, this, [] { DesktopServices::openUrl(QUrl("https://www.minecraft.net/credits")); });
        box.exec();
    });
    auto* error = new QLabel(this);
    error->setObjectName("minecraftOptionsError"); error->setTextFormat(Qt::PlainText); error->setWordWrap(true);
    layout->addWidget(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this);
    buttons->button(QDialogButtonBox::Save)->setObjectName("saveMinecraftOptions");
    buttons->button(QDialogButtonBox::Reset)->setText(tr("Stop sharing all options"));
    connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, this, [this] { for (const auto& field : m_fields) field.common->setChecked(false); });
    connect(buttons, &QDialogButtonBox::accepted, this, [this, error] {
        const auto result = this->profile().validate();
        error->setText(result ? QString() : result.error());
        if (result) accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

GameOptions::Profile MinecraftOptionsDialog::profile() const
{
    GameOptions::Profile profile;
    profile.enabled = m_enabled->isChecked();
    for (const auto& field : m_fields) if (field.common->isChecked()) profile.values.insert(field.key, field.read());
    return profile;
}
