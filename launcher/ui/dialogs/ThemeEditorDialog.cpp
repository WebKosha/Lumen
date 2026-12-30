// SPDX-License-Identifier: GPL-3.0-only
#include "ThemeEditorDialog.h"

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScreen>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QUuid>
#include <QVBoxLayout>
#include "ui/SettingsWheelGuard.h"
#include "ui/widgets/FontSelection.h"

ThemeEditorDialog::ThemeEditorDialog(LumenThemeData definition, QString themesDirectory, QString editingId, QWidget* parent,
                                   ThemeManager* manager)
     : LivePreviewDialog(parent), m_directory(std::move(themesDirectory)), m_editingId(std::move(editingId)), m_session(manager)
{
    setWindowTitle(tr("Theme editor"));
    setObjectName("themeEditor");
    // Also protect standalone editor/test hosts that do not use Application.
    auto* wheelGuard = new SettingsWheelGuard(this);
    qApp->installEventFilter(wheelGuard);
    setWindowModality(Qt::NonModal);
    resize(450, 710);
    setMinimumSize(390, 400);
    auto* layout = new QVBoxLayout(this);
    auto* note = new QLabel(tr("Changes appear live in the main Lumen window. Move this editor beside it. Save to keep the changes; Cancel restores the original theme."), this);
    note->setObjectName("liveEditingHint");
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* formWidget = new QWidget(scroll);
    auto* form = new QFormLayout(formWidget);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_name = new QLineEdit(formWidget);
    m_name->setObjectName("themeName");
    m_name->setMaxLength(64);
    form->addRow(tr("Название"), m_name);
    const QMap<QString, QString> labels{
        { "window", tr("Окно") }, { "panel", tr("Панели и кнопки") }, { "base", tr("Поля и списки") },
        { "text", tr("Текст") }, { "muted", tr("Вторичный текст") }, { "accent", tr("Акцент") },
        { "accentText", tr("Текст на акценте") }, { "border", tr("Границы") },
        { "titleBar", tr("Заголовок окна") }, { "titleText", tr("Текст заголовка") }
    };
    for (const auto& key : LumenThemeData::colorKeys()) {
        auto* row = new QWidget(formWidget);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto* value = new QLineEdit(row);
        value->setObjectName("color_" + key);
        value->setMaxLength(7);
        value->setAccessibleName(labels.value(key));
        auto* picker = new QPushButton(tr("Цвет…"), row);
        picker->setObjectName("pick_" + key);
        rowLayout->addWidget(value, 1);
        rowLayout->addWidget(picker);
        m_colors.insert(key, value);
        form->addRow(labels.value(key), row);
        connect(value, &QLineEdit::textChanged, this, &ThemeEditorDialog::updatePreview);
        connect(picker, &QPushButton::clicked, this, [this, value] {
            const auto previous = value->text();
            QColorDialog picker(QColor(value->text()), this);
            picker.setOption(QColorDialog::DontUseNativeDialog);
            connect(&picker, &QColorDialog::currentColorChanged, value, [value](const QColor& color) { value->setText(color.name()); });
            if (picker.exec() == QDialog::Accepted)
                value->setText(picker.selectedColor().name());
            else value->setText(previous);
        });
    }
    m_font = new QFontComboBox(formWidget);
    m_font->setObjectName("themeFont");
    form->addRow(tr("Шрифт"), FontSelection::wrap(m_font, QDir(m_directory).filePath("_fonts"),
                 [this](const QString& error) { m_error->setText(error); }, formWidget));
    auto addNumber = [this, form, formWidget](const QString& label, const QString& name, int minimum, int maximum) {
        auto* number = new QSpinBox(formWidget);
        number->setObjectName(name);
        number->setRange(minimum, maximum);
        form->addRow(label, number);
        connect(number, &QSpinBox::valueChanged, this, &ThemeEditorDialog::updatePreview);
        return number;
    };
    m_size = addNumber(tr("Размер шрифта"), "themeFontSize", 8, 20);
    m_radius = addNumber(tr("Скругление элементов"), "themeRadius", 0, 20);
    m_spacing = addNumber(tr("Отступы"), "themeSpacing", 3, 14);
    scroll->setWidget(formWidget);
    layout->addWidget(scroll, 1);
    m_error = new QLabel(this);
    m_error->setWordWrap(true);
    m_error->setObjectName("themeError");
    layout->addWidget(m_error);
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this);
    m_buttons->button(QDialogButtonBox::Save)->setText(tr("Сохранить и применить"));
    m_buttons->button(QDialogButtonBox::Save)->setObjectName("saveTheme");
    m_buttons->button(QDialogButtonBox::Cancel)->setText(tr("Отмена"));
    m_buttons->button(QDialogButtonBox::Reset)->setText(tr("Цвета по умолчанию"));
    if (!m_editingId.isEmpty()) {
        auto* copy = m_buttons->addButton(tr("Сохранить копию"), QDialogButtonBox::ActionRole);
        connect(copy, &QPushButton::clicked, this, [this] { saveTheme(true); });
    }
    layout->addWidget(m_buttons);
    connect(m_buttons, &QDialogButtonBox::accepted, this, [this] { saveTheme(false); });
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, this, [this] {
        LumenThemeData defaults;
        defaults.name = m_name->text();
        loadControls(defaults);
    });
    connect(m_name, &QLineEdit::textChanged, this, &ThemeEditorDialog::updatePreview);
    connect(m_font, &QFontComboBox::currentFontChanged, this, &ThemeEditorDialog::updatePreview);
    loadControls(definition);
}

ThemeEditorDialog::~ThemeEditorDialog()
{
    m_session.restore();
}

void ThemeEditorDialog::done(int result)
{
    m_session.restore();
    LivePreviewDialog::done(result);
}

void ThemeEditorDialog::loadControls(const LumenThemeData& definition)
{
    // Loading a complete form must not inspect half-initialized controls.
    const QSignalBlocker nameBlocker(m_name), fontBlocker(m_font), sizeBlocker(m_size),
        radiusBlocker(m_radius), spacingBlocker(m_spacing);
    m_name->setText(definition.name);
    m_font->setCurrentFont(QFont(definition.fontFamily));
    m_size->setValue(definition.fontSize);
    m_radius->setValue(definition.radius);
    m_spacing->setValue(definition.spacing);
    for (auto it = m_colors.cbegin(); it != m_colors.cend(); ++it) {
        const QSignalBlocker blocker(it.value());
        it.value()->setText(definition.colors.value(it.key()).name());
    }
    updatePreview();
}

Result<LumenThemeData> ThemeEditorDialog::readControls() const
{
    LumenThemeData data;
    data.name = m_name->text().trimmed();
    data.fontFamily = m_font->currentFont().family();
    data.fontSize = m_size->value();
    data.radius = m_radius->value();
    data.spacing = m_spacing->value();
    for (auto it = m_colors.cbegin(); it != m_colors.cend(); ++it) {
        const QColor color(it.value()->text());
        if (!color.isValid() || color.alpha() != 255)
            return std::unexpected(tr("Введите цвет в формате #RRGGBB: %1").arg(it.key()));
        data.colors[it.key()] = color;
    }
    return LumenThemeData::decode(data.encode());
}

void ThemeEditorDialog::updatePreview()
{
    const auto definition = readControls();
    m_buttons->button(QDialogButtonBox::Save)->setEnabled(definition.has_value());
    m_error->setText(definition ? QString() : definition.error());
    if (definition) {
        m_session.apply(*definition);
    }
}

void ThemeEditorDialog::saveTheme(bool copy)
{
    const auto definition = readControls();
    if (!definition) {
        m_error->setText(definition.error());
        return;
    }
    QString id = copy ? QString() : m_editingId;
    static const QRegularExpression safeId("^[a-zA-Z0-9_-]{1,80}$");
    if (LumenTheme::isBuiltInId(id) || (!id.isEmpty() && !safeId.match(id).hasMatch())) {
        m_error->setText(tr("Эту тему можно сохранить только как новую копию."));
        return;
    }
    if (id.isEmpty())
        id = "lumen-" + QUuid::createUuid().toString(QUuid::Id128);
    QDir root(m_directory);
    const auto directory = root.filePath(id);
    const auto filename = QDir(directory).filePath("theme.json");
    if (QFileInfo(directory).isSymLink() || QFileInfo(filename).isSymLink() || !QDir().mkpath(directory)) {
        m_error->setText(tr("Не удалось создать папку темы. Существующие файлы не изменены."));
        return;
    }
    const auto saved = definition->save(filename);
    if (!saved) {
        m_error->setText(saved.error());
        return;
    }
    m_savedId = id;
    QDialog::accept();
}
