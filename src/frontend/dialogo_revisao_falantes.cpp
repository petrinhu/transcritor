#include "frontend/dialogo_revisao_falantes.hpp"
#include "frontend/gate_revisao_falantes.hpp"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QWidget>

struct DialogoRevisaoFalantes::Impl {
    QStringList pendentes;          // ids opacos ainda pendentes (mutável)
    QStringList descartados;        // ids removidos como ruído
    QMap<QString, QString> aliases; // display por falante_id (atualizado ao nomear)

    QPushButton* botaoExportar = nullptr;
    QPushButton* botaoCancelar = nullptr;

    // Linha por falante: o container some quando o falante é nomeado/descartado.
    QMap<QString, QWidget*> linhas;
    QMap<QString, QLineEdit*> campos;
};

DialogoRevisaoFalantes::DialogoRevisaoFalantes(const QStringList& pendentes,
                                               const QMap<QString, QString>& aliases,
                                               QWidget* parent)
    : QDialog(parent), d_(std::make_unique<Impl>()) {
    d_->pendentes = pendentes;
    d_->aliases = aliases;
    construirUi();
    reavaliarPendencias();
}

DialogoRevisaoFalantes::~DialogoRevisaoFalantes() {
    // LGPD: zerar nomes digitados (PII em claro) e o mapa de aliases antes de soltar.
    for (auto* campo : d_->campos) {
        QString t = campo->text();
        t.fill(QChar(0));
        campo->clear();
    }
    for (auto it = d_->aliases.begin(); it != d_->aliases.end(); ++it)
        it.value().fill(QChar(0));
}

void DialogoRevisaoFalantes::construirUi() {
    setObjectName("dialogoRevisaoFalantes");
    setWindowTitle("Revisão obrigatória de falantes");
    setModal(true);
    setMinimumWidth(440);

    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel("Antes de exportar o prontuário, identifique cada falante.\n"
                             "Dê um nome ou rótulo clínico (ex.: \"Paciente\", \"Acompanhante\"), "
                             "ou descarte como ruído. \"PACIENTE_N\" não conta como nomeado.",
                             this);
    intro->setObjectName("labelIntro");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* area = new QScrollArea(this);
    area->setObjectName("areaPendentes");
    area->setWidgetResizable(true);
    auto* conteudo = new QWidget(area);
    auto* listaLayout = new QVBoxLayout(conteudo);

    for (const QString& fid : d_->pendentes) {
        auto* grupo = new QGroupBox(conteudo);
        grupo->setObjectName("linha_" + fid);
        auto* gl = new QVBoxLayout(grupo);

        const QString display = d_->aliases.value(fid, fid);
        auto* rotulo = new QLabel("Falante: " + display, grupo);
        rotulo->setObjectName("rotulo_" + fid);
        gl->addWidget(rotulo);

        auto* linhaNome = new QHBoxLayout();
        auto* campo = new QLineEdit(grupo);
        campo->setObjectName("nome_" + fid);
        campo->setPlaceholderText("Nome ou rótulo clínico");
        auto* aplicar = new QPushButton("Aplicar", grupo);
        aplicar->setObjectName("aplicar_" + fid);
        connect(aplicar, &QPushButton::clicked, this, [this, fid] { aplicarNome(fid); });
        connect(campo, &QLineEdit::returnPressed, this, [this, fid] { aplicarNome(fid); });
        linhaNome->addWidget(campo);
        linhaNome->addWidget(aplicar);
        gl->addLayout(linhaNome);

        auto* botaoDescartar = new QPushButton("Descartar como ruído", grupo);
        botaoDescartar->setObjectName("descartar_" + fid);
        connect(botaoDescartar, &QPushButton::clicked, this, [this, fid] { descartar(fid); });
        gl->addWidget(botaoDescartar);

        listaLayout->addWidget(grupo);
        d_->linhas.insert(fid, grupo);
        d_->campos.insert(fid, campo);
    }
    listaLayout->addStretch();
    area->setWidget(conteudo);
    layout->addWidget(area);

    auto* botoes = new QHBoxLayout();
    d_->botaoCancelar = new QPushButton("Cancelar", this);
    d_->botaoCancelar->setObjectName("botaoCancelar");
    d_->botaoExportar = new QPushButton("Exportar", this);
    d_->botaoExportar->setObjectName("botaoExportar");
    d_->botaoExportar->setDefault(true);
    botoes->addStretch();
    botoes->addWidget(d_->botaoCancelar);
    botoes->addWidget(d_->botaoExportar);
    layout->addLayout(botoes);

    connect(d_->botaoExportar, &QPushButton::clicked, this, &QDialog::accept);
    connect(d_->botaoCancelar, &QPushButton::clicked, this, &QDialog::reject);
}

void DialogoRevisaoFalantes::aplicarNome(const QString& falanteId) {
    auto itCampo = d_->campos.find(falanteId);
    if (itCampo == d_->campos.end())
        return;
    const QString nome = itCampo.value()->text().trimmed();
    // Rótulo vazio ou ainda genérico não resolve a pendência.
    if (nome.isEmpty() || GateRevisaoFalantes::ehRotuloGenerico(nome))
        return;

    d_->aliases[falanteId] = nome;
    emit falanteNomeado(falanteId, nome);

    d_->pendentes.removeAll(falanteId);
    if (auto* linha = d_->linhas.value(falanteId))
        linha->hide();
    reavaliarPendencias();
}

void DialogoRevisaoFalantes::descartar(const QString& falanteId) {
    if (!d_->descartados.contains(falanteId))
        d_->descartados.append(falanteId);

    d_->pendentes.removeAll(falanteId);
    if (auto* linha = d_->linhas.value(falanteId))
        linha->hide();
    reavaliarPendencias();
}

void DialogoRevisaoFalantes::reavaliarPendencias() {
    // Exportar habilita só com zero pendências (gate bloqueante).
    if (d_->botaoExportar)
        d_->botaoExportar->setEnabled(d_->pendentes.isEmpty());
}

QStringList DialogoRevisaoFalantes::descartados() const {
    return d_->descartados;
}

QMap<QString, QString> DialogoRevisaoFalantes::aliasesFinais() const {
    return d_->aliases;
}
