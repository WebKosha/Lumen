// SPDX-License-Identifier: GPL-3.0-only
#include "BackgroundSettingsWidget.h"

#include <QColorDialog>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHideEvent>
#include <QShowEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QVBoxLayout>

class WallpaperPreview final : public QWidget {
   public:
    explicit WallpaperPreview(QWidget* parent) : QWidget(parent), m_painter(this)
    {
        setMinimumHeight(105);
        connect(&m_painter, &WallpaperPainter::frameUpdated, this, QOverload<>::of(&QWidget::update));
    }
    WallpaperPainter* player() { return &m_painter; }
    Result<> configure(const WallpaperConfig& config)
    {
        const auto result = m_painter.setConfig(config);
        update();
        return result;
    }

   protected:
    void showEvent(QShowEvent* event) override { QWidget::showEvent(event); m_painter.setActive(true); }
    void hideEvent(QHideEvent* event) override { m_painter.setActive(false); QWidget::hideEvent(event); }
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().base());
        m_painter.paint(&painter, rect(), palette());
    }

   private:
    WallpaperPainter m_painter;
};

BackgroundSettingsWidget::BackgroundSettingsWidget(SettingsObject* settings, QWidget* parent)
    : QWidget(parent), m_settings(settings)
{
    setObjectName("backgroundSettings");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* box = new QGroupBox(tr("Фон рабочей области"), this);
    m_box = box;
    outer->addWidget(box);
    auto* layout = new QVBoxLayout(box);
    auto* hint = new QLabel(tr("Фон и коты — независимые слои. Отключение кота не отключает выбранный фон."), box);
    m_hint = hint;
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* form = new QFormLayout;
    m_form = form;
    m_mode = new QComboBox(box);
    m_mode->setObjectName("backgroundMode");
    m_mode->addItem(tr("Из темы лаунчера"), "theme");
    m_mode->addItem(tr("Однотонный цвет"), "color");
    m_mode->addItem(tr("Своя картинка"), "image");
    form->addRow(tr("Вариант"), m_mode);
    auto* imageRow = new QWidget(box);
    auto* imageLayout = new QHBoxLayout(imageRow);
    imageLayout->setContentsMargins(0, 0, 0, 0);
    m_image = new QLineEdit(imageRow);
    m_image->setObjectName("backgroundImage");
    m_image->setPlaceholderText(tr("PNG, JPG, WebP, GIF, MP4, WebM, MKV"));
    auto* browse = new QPushButton(tr("Выбрать…"), imageRow);
    m_browse = browse;
    imageLayout->addWidget(m_image, 1);
    imageLayout->addWidget(browse);
    form->addRow(tr("Background file"), imageRow);
    auto* colorRow = new QWidget(box);
    auto* colorLayout = new QHBoxLayout(colorRow);
    colorLayout->setContentsMargins(0, 0, 0, 0);
    m_color = new QLineEdit(colorRow);
    m_color->setObjectName("backgroundColor");
    m_color->setMaxLength(7);
    auto* chooseColor = new QPushButton(tr("Цвет…"), colorRow);
    m_picker = chooseColor;
    colorLayout->addWidget(m_color, 1);
    colorLayout->addWidget(chooseColor);
    form->addRow(tr("Цвет подложки"), colorRow);
    m_fit = new QComboBox(box);
    m_fit->setObjectName("backgroundFit");
    m_fit->addItem(tr("Заполнить с обрезкой"), "cover");
    m_fit->addItem(tr("Вписать целиком"), "contain");
    m_fit->addItem(tr("Растянуть"), "stretch");
    m_fit->addItem(tr("По центру, без увеличения"), "center");
    form->addRow(tr("Масштабирование"), m_fit);
    auto* numericRow = new QWidget(box);
    auto* numericLayout = new QHBoxLayout(numericRow);
    numericLayout->setContentsMargins(0, 0, 0, 0);
    m_opacity = new QSpinBox(numericRow);
    m_opacity->setObjectName("backgroundOpacity");
    m_opacity->setRange(0, 100);
    m_opacity->setSuffix(" %");
    m_dim = new QSpinBox(numericRow);
    m_dim->setObjectName("backgroundDim");
    m_dim->setRange(0, 90);
    m_dim->setSuffix(" %");
    numericLayout->addWidget(m_opacity);
    m_dimLabel = new QLabel(tr("Затемнение"), numericRow);
    numericLayout->addWidget(m_dimLabel);
    numericLayout->addWidget(m_dim);
    numericLayout->addStretch();
    form->addRow(tr("Непрозрачность"), numericRow);
    layout->addLayout(form);
    m_mode->addItem(tr("Animated GIF"), "gif");
    m_mode->addItem(tr("Video (silent, looped)"), "video");
    m_autoTheme = new QCheckBox(tr("Adapt theme colors to GIF / video"), box);
    m_autoTheme->setObjectName("backgroundAutoTheme");
    m_autoTheme->setToolTip(tr("Temporary colors from the current frame. Switching this off restores your chosen theme."));
    layout->addWidget(m_autoTheme);
    m_preview = new WallpaperPreview(box);
    m_preview->setObjectName("backgroundPreview");
    layout->addWidget(m_preview);
    m_error = new QLabel(box);
    m_error->setObjectName("backgroundError");
    m_error->setTextFormat(Qt::PlainText);
    m_error->setWordWrap(true);
    layout->addWidget(m_error);
    const auto config = WallpaperConfig::read(settings);
    m_mode->setCurrentIndex(qMax(0, m_mode->findData(config.mode)));
    m_image->setText(config.image);
    m_color->setText(config.color.name());
    m_fit->setCurrentIndex(qMax(0, m_fit->findData(config.fit)));
    m_opacity->setValue(config.opacity);
    m_dim->setValue(config.dim);
    m_autoTheme->setChecked(config.autoTheme);
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this, imageRow, colorRow, numericRow](int) {
        const auto mode = m_mode->currentData().toString();
        const bool media = mode == "image" || mode == "gif" || mode == "video";
        imageRow->setEnabled(media);
        colorRow->setEnabled(mode != "theme");
        numericRow->setEnabled(mode != "theme");
        m_fit->setEnabled(media);
        m_autoTheme->setEnabled(mode == "gif" || mode == "video");
        updatePreview();
    });
    imageRow->setEnabled(config.isMedia());
    colorRow->setEnabled(config.mode != "theme");
    numericRow->setEnabled(config.mode != "theme");
    m_fit->setEnabled(config.isMedia());
    m_autoTheme->setEnabled(config.isAnimated());
    connect(m_autoTheme, &QCheckBox::toggled, this, &BackgroundSettingsWidget::updatePreview);
    connect(m_preview->player(), &WallpaperPainter::playbackError, this, [this](const QString& error) { m_error->setText(error); });
    connect(m_fit, &QComboBox::currentIndexChanged, this, &BackgroundSettingsWidget::updatePreview);
    connect(m_image, &QLineEdit::editingFinished, this, &BackgroundSettingsWidget::updatePreview);
    connect(m_color, &QLineEdit::textChanged, this, &BackgroundSettingsWidget::updatePreview);
    connect(m_opacity, &QSpinBox::valueChanged, this, &BackgroundSettingsWidget::updatePreview);
    connect(m_dim, &QSpinBox::valueChanged, this, &BackgroundSettingsWidget::updatePreview);
    connect(browse, &QPushButton::clicked, this, [this] {
        const auto filename = QFileDialog::getOpenFileName(this, tr("Фон Lumen"), {},
            tr("Background files (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.mp4 *.webm *.mkv *.mov *.m4v *.avi)"));
        if (!filename.isEmpty()) {
            m_image->setText(filename);
            const auto suffix = QFileInfo(filename).suffix().toLower();
            const auto mode = suffix == "gif" ? "gif" : QStringList{ "mp4", "webm", "mkv", "mov", "m4v", "avi" }.contains(suffix) ? "video" : "image";
            m_mode->setCurrentIndex(m_mode->findData(mode));
            updatePreview();
        }
    });
    connect(chooseColor, &QPushButton::clicked, this, [this] {
        const auto previous = m_color->text();
        QColorDialog picker(QColor(m_color->text()), this);
        picker.setOption(QColorDialog::DontUseNativeDialog);
        connect(&picker, &QColorDialog::currentColorChanged, this, [this](const QColor& color) { m_color->setText(color.name()); });
        if (picker.exec() == QDialog::Accepted)
            m_color->setText(picker.selectedColor().name());
        else m_color->setText(previous);
    });
    updatePreview();
}

WallpaperConfig BackgroundSettingsWidget::readControls() const
{
    WallpaperConfig config;
    config.mode = m_mode->currentData().toString();
    config.image = m_image->text().trimmed();
    config.color = QColor(m_color->text());
    config.fit = m_fit->currentData().toString();
    config.opacity = m_opacity->value();
    config.dim = m_dim->value();
    config.autoTheme = m_autoTheme->isChecked();
    return config;
}

void BackgroundSettingsWidget::setAutoTheme(bool enabled)
{
    m_autoTheme->setChecked(enabled);
}

void BackgroundSettingsWidget::setConfig(const WallpaperConfig& config)
{
    const QSignalBlocker mode(m_mode), image(m_image), color(m_color), fit(m_fit), opacity(m_opacity), dim(m_dim), automatic(m_autoTheme);
    m_mode->setCurrentIndex(qMax(0, m_mode->findData(config.mode)));
    m_image->setText(config.image);
    m_color->setText(config.color.name());
    m_fit->setCurrentIndex(qMax(0, m_fit->findData(config.fit)));
    m_opacity->setValue(config.opacity);
    m_dim->setValue(config.dim);
    m_autoTheme->setChecked(config.autoTheme);
    m_image->parentWidget()->setEnabled(config.isMedia());
    m_color->parentWidget()->setEnabled(config.mode != "theme");
    m_opacity->parentWidget()->setEnabled(config.mode != "theme");
    m_fit->setEnabled(config.isMedia());
    m_autoTheme->setEnabled(config.isAnimated());
    updatePreview();
}

void BackgroundSettingsWidget::updatePreview()
{
    const auto config = readControls();
    if (!config.color.isValid() && config.mode != "theme") {
        m_error->setText(tr("Введите цвет в формате #RRGGBB."));
        return;
    }
    const auto result = m_preview->configure(config);
    m_error->setText(result ? QString() : result.error());
    if (result) emit configurationChanged(config);
}

Result<> BackgroundSettingsWidget::applySettings()
{
    const auto config = readControls();
    if (!config.color.isValid() && config.mode != "theme")
        return std::unexpected(tr("Введите цвет фона в формате #RRGGBB."));
    TRY(m_preview->configure(config));
    if (!m_preview->player()->lastError().isEmpty())
        return std::unexpected(m_preview->player()->lastError());
    const auto stored = WallpaperConfig::read(m_settings);
    if (config.mode == "video" && (stored.mode != "video" || stored.image != config.image) &&
        m_preview->player()->decodedSize().isEmpty())
        return std::unexpected(tr("Wait for the first video frame in the preview, then apply."));
    config.write(m_settings);
    return {};
}

void BackgroundSettingsWidget::retranslateUi()
{
    m_box->setTitle(tr("Фон рабочей области"));
    m_hint->setText(tr("Фон и коты — независимые слои. Отключение кота не отключает выбранный фон."));
    m_browse->setText(tr("Выбрать…"));
    m_picker->setText(tr("Цвет…"));
    m_dimLabel->setText(tr("Затемнение"));
    m_autoTheme->setText(tr("Adapt theme colors to GIF / video"));
    m_autoTheme->setToolTip(tr("Temporary colors from the current frame. Switching this off restores your chosen theme."));
    m_image->setPlaceholderText(tr("PNG, JPG, WebP, GIF, MP4, WebM, MKV"));
    m_mode->setItemText(0, tr("Из темы лаунчера"));
    m_mode->setItemText(1, tr("Однотонный цвет"));
    m_mode->setItemText(2, tr("Своя картинка"));
    m_mode->setItemText(3, tr("Animated GIF"));
    m_mode->setItemText(4, tr("Video (silent, looped)"));
    m_fit->setItemText(0, tr("Заполнить с обрезкой"));
    m_fit->setItemText(1, tr("Вписать целиком"));
    m_fit->setItemText(2, tr("Растянуть"));
    m_fit->setItemText(3, tr("По центру, без увеличения"));
    qobject_cast<QLabel*>(m_form->labelForField(m_mode))->setText(tr("Вариант"));
    qobject_cast<QLabel*>(m_form->labelForField(m_image->parentWidget()))->setText(tr("Background file"));
    qobject_cast<QLabel*>(m_form->labelForField(m_color->parentWidget()))->setText(tr("Цвет подложки"));
    qobject_cast<QLabel*>(m_form->labelForField(m_fit))->setText(tr("Масштабирование"));
    qobject_cast<QLabel*>(m_form->labelForField(m_opacity->parentWidget()))->setText(tr("Непрозрачность"));
    updatePreview();
}

void BackgroundSettingsWidget::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QWidget::changeEvent(event);
}
