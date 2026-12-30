// SPDX-License-Identifier: GPL-3.0-only
#include "LocalSkinDialog.h"
#include "LocalSkinCanvas.h"
#include "minecraft/skins/LocalSkin.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QVBoxLayout>
#include <memory>

LocalSkinDialog::LocalSkinDialog(const QString& directory, const QString& playerName, QWidget* parent) : QDialog(parent)
{
    setObjectName("localSkinDialog");
    setWindowTitle(tr("Local skin — %1").arg(playerName));
    resize(960,680);setMinimumSize(640,450);
    auto* layout=new QVBoxLayout(this);
    auto* actions=new QHBoxLayout;
    const auto button=[&](const QString& text, const QString& name, QLayout* row) {
        auto* result=new QPushButton(text,this);result->setObjectName(name);result->setAutoDefault(false);row->addWidget(result);return result;
    };
    auto* open=button(tr("Import PNG"),"localSkinImport",actions);
    auto* blank=button(tr("New skin"),"localSkinNew",actions);
    auto* exportPng=button(tr("Export PNG"),"localSkinExport",actions);
    actions->addStretch();
    auto* undo=button(tr("Undo"),"localSkinUndo",actions);
    auto* redo=button(tr("Redo"),"localSkinRedo",actions);
    layout->addLayout(actions);
    auto* split=new QSplitter(this);
    auto* controlsScroll=new QScrollArea(split);
    controlsScroll->setObjectName("localSkinControls");
    controlsScroll->setFrameShape(QFrame::NoFrame);
    controlsScroll->setWidgetResizable(true);
    controlsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* controls=new QWidget(controlsScroll);
    auto* form=new QFormLayout(controls);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto* tool=new QComboBox(controls);tool->setObjectName("localSkinTool");
    tool->addItems({tr("Rotate"),tr("Brush"),tr("Eraser"),tr("Fill face"),tr("Color picker")});
    form->addRow(tr("Tool"),tool);
    auto* brush=new QSpinBox(controls);brush->setRange(1,8);brush->setObjectName("localSkinBrushSize");
    form->addRow(tr("Brush size"),brush);
    auto* color=new QPushButton("#FFFFFF",controls);color->setObjectName("localSkinColor");color->setAutoDefault(false);
    form->addRow(tr("Color"),color);
    auto* model=new QComboBox(controls);model->setObjectName("localSkinModel");model->addItems({tr("Classic (Steve)"),tr("Slim (Alex)")});
    form->addRow(tr("Model"),model);
    auto* layer=new QComboBox(controls);layer->setObjectName("localSkinLayer");layer->addItems({tr("Base"),tr("Outer layer")});
    form->addRow(tr("Paint layer"),layer);
    auto* view=new QComboBox(controls);view->addItems({tr("3D model"),tr("2D texture")});view->setObjectName("localSkinView");
    form->addRow(tr("View"),view);
    auto* showBase=new QCheckBox(tr("Show base layer"),controls);showBase->setObjectName("localSkinShowBase");showBase->setChecked(true);form->addRow(showBase);
    auto* showOverlay=new QCheckBox(tr("Show outer layer"),controls);showOverlay->setObjectName("localSkinShowOverlay");showOverlay->setChecked(true);form->addRow(showOverlay);
    auto* parts=new QGroupBox(tr("Visibility"),controls);parts->setObjectName("localSkinParts");
    parts->setAccessibleName(tr("Body part visibility"));
    auto* visibility=new QGridLayout(parts);visibility->setContentsMargins(8,16,8,8);visibility->setHorizontalSpacing(6);
    visibility->setColumnStretch(0,1);
    const auto heading=[&](const QString& text,int column,int span=1){
        auto* label=new QLabel(text,parts);label->setWordWrap(true);visibility->addWidget(label,0,column,1,span);
    };
    heading(tr("Body part"),0);heading(tr("Base"),1);heading(tr("Outer"),2);
    const QStringList partNames{tr("Head"),tr("Torso"),tr("Right arm"),tr("Left arm"),tr("Right leg"),tr("Left leg")};
    struct PartControls { LocalSkinCanvas::BodyPart part;QCheckBox* base;QCheckBox* outer; };
    QVector<PartControls> partControls;
    for(int i=0;i<partNames.size();++i){
        const auto check=[&](const QString& suffix,const QString& name,int column){
            auto* box=new QCheckBox(parts);box->setChecked(true);
            box->setObjectName("localSkinPart"+suffix+QString::number(i));
            box->setAccessibleName(name);box->setToolTip(name);
            visibility->addWidget(box,i+1,column,Qt::AlignCenter);return box;
        };
        auto* label=new QLabel(partNames[i],parts);label->setWordWrap(true);
        label->setObjectName("localSkinPartLabel"+QString::number(i));visibility->addWidget(label,i+1,0);
        auto* base=check("Base",partNames[i]+" — "+tr("Base"),1);label->setBuddy(base);
        auto* outer=check("Outer",partNames[i]+" — "+tr("Outer layer"),2);
        partControls.append({static_cast<LocalSkinCanvas::BodyPart>(i),base,outer});
    }
    parts->setToolTip(tr("Hide a body part or either layer without changing the PNG."));
    form->addRow(parts);
    auto* showAll=new QPushButton(tr("Show all"),controls);showAll->setObjectName("localSkinShowAll");showAll->setAutoDefault(false);form->addRow(showAll);
    auto* grid=new QCheckBox(tr("Pixel grid"),controls);form->addRow(grid);
    auto* reset=new QPushButton(tr("Reset camera"),controls);reset->setAutoDefault(false);form->addRow(reset);
    auto* hint=new QLabel(tr("Drag to rotate; right drag works with any tool. Wheel zooms, middle drag pans. Paint on the model or its 2D texture."),controls);
    hint->setWordWrap(true);form->addRow(hint);
    auto* privacy=new QLabel(tr("Local PNG only. Nothing is uploaded to Mojang or Ely.by. Enable local skins when creating an instance; LAN players need the matching skin mod too."),controls);
    privacy->setObjectName("localSkinPrivacy");
    privacy->setWordWrap(true);form->addRow(privacy);
    controls->setMinimumWidth(200);
    controlsScroll->setMinimumWidth(305);controlsScroll->setMaximumWidth(400);
    controlsScroll->setWidget(controls);
    auto* canvas=new LocalSkinCanvas(split);
    split->addWidget(controlsScroll);split->addWidget(canvas);split->setStretchFactor(1,1);split->setSizes({315,620});
    layout->addWidget(split,1);
    auto* error=new QLabel(this);error->setObjectName("localSkinError");error->setTextFormat(Qt::PlainText);error->setWordWrap(true);layout->addWidget(error);
    auto* footer=new QHBoxLayout;
    auto* disable=button(tr("Disable local skin"),"localSkinDisable",footer);
    footer->addStretch();
    auto* apply=button(tr("Apply local skin"),"localSkinApply",footer);
    apply->setProperty("accent",true);
    auto* cancel=button(tr("Cancel"),"localSkinCancel",footer);
    layout->addLayout(footer);
    const auto initial=LocalSkin::read(directory);
    if(initial){canvas->setImage(initial->image);model->setCurrentIndex(initial->slim?1:0);canvas->setSlim(initial->slim);}
    else{error->setText(initial.error());apply->setEnabled(false);}
    auto selectedColor=std::make_shared<QColor>(Qt::white);
    const auto setColor=[canvas,color,selectedColor](const QColor& value){
        *selectedColor=value;canvas->setColor(value);color->setText(value.name(value.alpha()==255?QColor::HexRgb:QColor::HexArgb).toUpper());
        color->setIcon(QIcon());
        QPixmap swatch(16,16);swatch.fill(value);color->setIcon(QIcon(swatch));
    };
    setColor(*selectedColor);
    connect(color,&QPushButton::clicked,this,[this,selectedColor,setColor]{
        const auto chosen=QColorDialog::getColor(*selectedColor,this,tr("Brush color"),QColorDialog::ShowAlphaChannel);
        if(chosen.isValid())setColor(chosen);
    });
    connect(canvas,&LocalSkinCanvas::colorPicked,this,setColor);
    connect(tool,&QComboBox::currentIndexChanged,this,[canvas](int index){canvas->setTool(LocalSkinCanvas::Tool(index));});
    connect(brush,&QSpinBox::valueChanged,canvas,&LocalSkinCanvas::setBrushSize);
    connect(model,&QComboBox::currentIndexChanged,this,[canvas](int index){canvas->setSlim(index==1);});
    connect(layer,&QComboBox::currentIndexChanged,this,[canvas,showBase,showOverlay](int index){canvas->setOverlay(index==1);(index==1?showOverlay:showBase)->setChecked(true);});
    connect(showBase,&QCheckBox::toggled,canvas,&LocalSkinCanvas::setShowBase);
    connect(showOverlay,&QCheckBox::toggled,canvas,&LocalSkinCanvas::setShowOverlay);
    for(const auto& row:partControls){
        connect(row.base,&QCheckBox::toggled,canvas,[canvas,part=row.part](bool visible){canvas->setPartLayerVisible(part,false,visible);});
        connect(row.outer,&QCheckBox::toggled,canvas,[canvas,part=row.part](bool visible){canvas->setPartLayerVisible(part,true,visible);});
    }
    connect(showAll,&QPushButton::clicked,this,[parts,showBase,showOverlay]{
        showBase->setChecked(true);showOverlay->setChecked(true);
        for(auto* box:parts->findChildren<QCheckBox*>())box->setChecked(true);
    });
    connect(grid,&QCheckBox::toggled,canvas,&LocalSkinCanvas::setGrid);
    connect(view,&QComboBox::currentIndexChanged,this,[canvas](int index){canvas->setFlat(index==1);canvas->resetView();});
    connect(reset,&QPushButton::clicked,canvas,&LocalSkinCanvas::resetView);
    connect(undo,&QPushButton::clicked,canvas,&LocalSkinCanvas::undo);
    connect(redo,&QPushButton::clicked,canvas,&LocalSkinCanvas::redo);
    connect(new QShortcut(QKeySequence::Undo,this),&QShortcut::activated,canvas,&LocalSkinCanvas::undo);
    connect(new QShortcut(QKeySequence::Redo,this),&QShortcut::activated,canvas,&LocalSkinCanvas::redo);
    connect(open,&QPushButton::clicked,this,[this,canvas,apply,error]{
        const auto path=QFileDialog::getOpenFileName(this,tr("Import local skin"),{},tr("PNG skins (*.png)"));if(path.isEmpty())return;
        const auto image=LocalSkin::importPng(path);
        if(!image){error->setText(image.error());return;}
        canvas->setImage(*image);apply->setEnabled(true);error->clear();
    });
    connect(blank,&QPushButton::clicked,this,[canvas,apply,error]{canvas->setImage(LocalSkin::blank());apply->setEnabled(true);error->clear();});
    connect(exportPng,&QPushButton::clicked,this,[this,canvas,error]{
        const auto path=QFileDialog::getSaveFileName(this,tr("Export local skin"),"skin.png",tr("PNG skins (*.png)"));if(path.isEmpty())return;
        QSaveFile file(path);
        if(!file.open(QIODevice::WriteOnly)||!canvas->image().save(&file,"PNG")||!file.commit())error->setText(file.errorString());
    });
    connect(apply,&QPushButton::clicked,this,[this,directory,canvas,model,error]{
        const auto saved=LocalSkin::save(directory,{canvas->image(),model->currentIndex()==1,true});
        if(saved)accept();else error->setText(saved.error());
    });
    connect(disable,&QPushButton::clicked,this,[this,directory,error]{
        const auto saved=LocalSkin::save(directory,{LocalSkin::blank(),false,false});
        if(saved)accept();else error->setText(saved.error());
    });
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
}
