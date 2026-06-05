#include "controle_max_falantes.hpp"
#include "utils/settings_keys.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSpinBox>

ControleMaxFalantes::ControleMaxFalantes(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* legenda = new QLabel("Falantes:", this);

    spin_ = new QSpinBox(this);
    spin_->setObjectName("spinMaxFalantes");
    spin_->setRange(SK::kDiarizacaoMaxFalantesMin, SK::kDiarizacaoMaxFalantesMax);
    spin_->setToolTip("Número máximo de pessoas conversando simultaneamente");

    QSettings settings;
    spin_->setValue(settings.value(SK::kDiarizacaoMaxFalantes,
                                   SK::kDiarizacaoMaxFalantesDefault).toInt());

    // Label textual fixo exigido pelo BUG 3 (d).
    auto* labelMax = new QLabel("(Max 09)", this);

    layout->addWidget(legenda);
    layout->addWidget(spin_);
    layout->addWidget(labelMax);

    connect(spin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &ControleMaxFalantes::aoMudarValor);
}

ControleMaxFalantes::~ControleMaxFalantes() = default;

int ControleMaxFalantes::valor() const {
    return spin_->value();
}

void ControleMaxFalantes::aoMudarValor(int novoValor) {
    // Persistência imediata: o ajuste pré-gravação reflete na outra tela ao reabrir.
    QSettings settings;
    settings.setValue(SK::kDiarizacaoMaxFalantes, novoValor);
    emit maxFalantesAlterado(novoValor);
}
