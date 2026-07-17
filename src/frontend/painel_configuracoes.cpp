#include "frontend/painel_configuracoes.hpp"
#include "backend/repositorio_perfil_voz.hpp" // W-M3/T6: segundo artefato da revogação
#include "foundation/IDownloadModelos.hpp"
#include "frontend/setup_wizard.hpp"
#include "middleware/gerenciador_dicionario.hpp"
#include "middleware/gerenciador_embeddings.hpp"
#include "utils/settings_keys.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>

#include <QButtonGroup>
#include <QRadioButton>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStandardPaths>

PainelConfiguracoes::PainelConfiguracoes(QWidget* parent, GerenciadorDicionario* dicionario,
                                         GerenciadorEmbeddings* embeddings,
                                         IDownloadModelos* download,
                                         RepositorioPerfilVoz* perfilVoz)
    : QDialog(parent), dicionario_(dicionario), embeddings_(embeddings), download_(download),
      perfilVoz_(perfilVoz) {
    // Fallback de composição: se a UI-mãe não injetou, criamos instâncias próprias.
    // dicionario_/embeddings_/perfilVoz_ sempre apontam para o objeto efetivamente usado.
    if (!dicionario_) {
        ownedDicionario_ = std::make_unique<GerenciadorDicionario>();
        dicionario_ = ownedDicionario_.get();
    }
    if (!embeddings_) {
        ownedEmbeddings_ = std::make_unique<GerenciadorEmbeddings>();
        embeddings_ = ownedEmbeddings_.get();
    }
    if (!perfilVoz_) {
        // RepositorioPerfilVoz() sem args resolve a chave-mestra do processo sozinho
        // (mesmo padrão de ownership duplo de ownedEmbeddings_ acima).
        ownedPerfilVoz_ = std::make_unique<RepositorioPerfilVoz>();
        perfilVoz_ = ownedPerfilVoz_.get();
    }

    setupUi();
    carregarConfiguracoes();
    detectarMicrofones();
    detectarModelos();
    recarregarListaSiglas();
}

PainelConfiguracoes::~PainelConfiguracoes() = default;

void PainelConfiguracoes::setupUi() {
    setWindowTitle("Preferências do Sistema");
    setMinimumWidth(600);
    setMinimumHeight(450);

    auto* mainLayout = new QVBoxLayout(this);

    tabs_ = new QTabWidget(this);
    tabs_->addTab(createHardwareTab(), "💻 Hardware");
    tabs_->addTab(createIATab(), "🧠 Inteligência");
    tabs_->addTab(createUITab(), "🎨 Interface");
    tabs_->addTab(createDicionarioTab(), "📖 Dicionário");
    tabs_->addTab(createPrivacidadeTab(), "🔒 Privacidade");

    mainLayout->addWidget(tabs_);

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    auto* btnOk = new QPushButton("Salvar Configurações", this);
    btnOk->setStyleSheet(
        "background-color: #3daee9; color: white; padding: 8px 16px; font-weight: bold;");
    auto* btnCancel = new QPushButton("Cancelar", this);
    btnLayout->addWidget(btnOk);
    btnLayout->addWidget(btnCancel);
    mainLayout->addLayout(btnLayout);

    connect(btnOk, &QPushButton::clicked, this, &PainelConfiguracoes::aceitarConfig);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

QWidget* PainelConfiguracoes::createHardwareTab() {
    auto* tab = new QWidget();
    auto* layout = new QFormLayout(tab);

    comboMicrofone_ = new QComboBox(this);
    comboMicrofone_->setToolTip("Selecione a fonte de áudio para captura");
    layout->addRow("Dispositivo de Áudio:", comboMicrofone_);

    auto* labelGpu = new QLabel("<b>Detecção de GPU:</b> Automática (CUDA/Vulkan)");
    labelGpu->setToolTip("O sistema utiliza automaticamente a GPU disponível para transcrever");
    layout->addRow("Aceleração:", labelGpu);

    auto* checkRuido = new QCheckBox("Ativar Supressão de Ruído Neural (RNNoise)");
    checkRuido->setChecked(true);
    checkRuido->setToolTip("Remove ruído de fundo (ar-condicionado, ventoinhas, trânsito)");
    layout->addRow("Áudio:", checkRuido);

    return tab;
}

QWidget* PainelConfiguracoes::createIATab() {
    auto* tab = new QWidget();
    auto* layout = new QFormLayout(tab);

    comboModelo_ = new QComboBox(this);
    comboModelo_->setObjectName("comboModelo");
    comboModelo_->setToolTip(
        "Selecione o modelo de transcrição. Apenas modelos já baixados aparecem aqui.");
    layout->addRow("Modelo Whisper:", comboModelo_);

    // BUG 2: atalho para reabrir o assistente de download quando nenhum modelo está
    // baixado. Oculto por padrão; popularModelosBaixados() o revela se necessário.
    btnAbrirAssistenteModelos_ = new QPushButton("Abrir assistente", this);
    btnAbrirAssistenteModelos_->setObjectName("btnAbrirAssistenteModelos");
    btnAbrirAssistenteModelos_->setToolTip(
        "Abre o assistente para baixar um modelo de transcrição");
    btnAbrirAssistenteModelos_->hide();
    layout->addRow(QString(), btnAbrirAssistenteModelos_);
    connect(btnAbrirAssistenteModelos_, &QPushButton::clicked, this,
            &PainelConfiguracoes::abrirAssistenteModelos);

    editEmbeddingMedico_ = new QLineEdit(this);
    editEmbeddingMedico_->setPlaceholderText("Caminho para o arquivo .bin");
    editEmbeddingMedico_->setToolTip("Caminho para o modelo de diarização (Speaker Recognition)");
    layout->addRow("Embedding Médico:", editEmbeddingMedico_);

    spinMaxFalantes_ = new QSpinBox(this);
    spinMaxFalantes_->setObjectName("spinMaxFalantes");
    spinMaxFalantes_->setRange(SK::kDiarizacaoMaxFalantesMin, SK::kDiarizacaoMaxFalantesMax);
    spinMaxFalantes_->setValue(SK::kDiarizacaoMaxFalantesDefault);
    spinMaxFalantes_->setToolTip("Número máximo de pessoas conversando simultaneamente (Max 09)");
    layout->addRow("Máximo de Falantes:", spinMaxFalantes_);

    // ID-351: controle de pessoas na consulta (medico + paciente + acompanhantes)
    comboAcompanhantes_ = new QComboBox(this);
    comboAcompanhantes_->setObjectName("comboAcompanhantes");
    comboAcompanhantes_->addItem("0", 0);
    comboAcompanhantes_->addItem("1", 1);
    comboAcompanhantes_->addItem("2", 2);
    comboAcompanhantes_->setToolTip(
        "Médico + paciente + acompanhantes = total de vozes que a diarização vai separar.");
    layout->addRow("Acompanhantes na consulta:", comboAcompanhantes_);
    auto* labelAcomp = new QLabel(
        "<i>Médico e paciente são fixos (2). Adicione acompanhantes se houver mais vozes.</i>",
        this);
    labelAcomp->setWordWrap(true);
    layout->addRow(QString(), labelAcomp);

    auto* labelPrompt =
        new QLabel("<i>Prompt: 'Transcrição médica em PT-BR, terminologia técnica...'</i>");
    labelPrompt->setToolTip("Instruções enviadas ao modelo para melhorar a precisão técnica");
    layout->addRow("Prompt Ativo:", labelPrompt);

    return tab;
}

QWidget* PainelConfiguracoes::createUITab() {
    auto* tab = new QWidget();
    auto* layout = new QVBoxLayout(tab);

    auto* groupPasta = new QGroupBox("Pasta de Exportação", tab);
    auto* groupLayout = new QVBoxLayout(groupPasta);

    QString pathDocs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString pathDesk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);

    radioPastaPadrao_ = new QRadioButton(QString("Documentos: %1").arg(pathDocs), this);
    radioPastaPadrao_->setToolTip("Salvar arquivos na pasta padrão de documentos do usuário");
    radioPastaDesktop_ = new QRadioButton(QString("Área de Trabalho: %1").arg(pathDesk), this);
    radioPastaDesktop_->setToolTip("Salvar arquivos na Área de Trabalho (Desktop)");
    radioPastaCustom_ = new QRadioButton("Personalizada:", this);
    radioPastaCustom_->setToolTip("Escolha uma pasta específica para salvar as transcrições");

    auto* customLayout = new QHBoxLayout();
    editPastaSaida_ = new QLineEdit(this);
    btnSelecionarPasta_ = new QPushButton("📂", this);
    btnSelecionarPasta_->setFixedWidth(40);
    btnSelecionarPasta_->setToolTip("Clique para procurar uma pasta...");
    customLayout->addWidget(editPastaSaida_);
    customLayout->addWidget(btnSelecionarPasta_);

    groupLayout->addWidget(radioPastaPadrao_);
    groupLayout->addWidget(radioPastaDesktop_);
    groupLayout->addWidget(radioPastaCustom_);
    groupLayout->addLayout(customLayout);

    layout->addWidget(groupPasta);

    auto* formExtras = new QFormLayout();
    checkAutoInjetar_ = new QCheckBox("Injetar texto automaticamente (DBus/Wayland)");
    checkAutoInjetar_->setChecked(true);
    checkAutoInjetar_->setToolTip(
        "Simula a digitação do texto transcrito diretamente no aplicativo em foco");
    formExtras->addRow("Automação:", checkAutoInjetar_);

    checkNotificacoes_ = new QCheckBox("Mostrar notificações de sistema");
    checkNotificacoes_->setToolTip("Exibe notificações no KDE Plasma ao iniciar/parar e erros");
    formExtras->addRow("Feedback:", checkNotificacoes_);

    layout->addLayout(formExtras);
    layout->addStretch();

    connect(radioPastaPadrao_, &QRadioButton::toggled, this,
            &PainelConfiguracoes::atualizarEstadoPasta);
    connect(radioPastaDesktop_, &QRadioButton::toggled, this,
            &PainelConfiguracoes::atualizarEstadoPasta);
    connect(radioPastaCustom_, &QRadioButton::toggled, this,
            &PainelConfiguracoes::atualizarEstadoPasta);
    connect(btnSelecionarPasta_, &QPushButton::clicked, this,
            &PainelConfiguracoes::selecionarPasta);

    return tab;
}

// ─── ID-276: aba Dicionário ────────────────────────────────────────────────
QWidget* PainelConfiguracoes::createDicionarioTab() {
    auto* tab = new QWidget();
    auto* layout = new QVBoxLayout(tab);

    auto* form = new QHBoxLayout();
    editSigla_ = new QLineEdit(this);
    editSigla_->setObjectName("editSiglaDicionario");
    editSigla_->setPlaceholderText("Sigla (ex: PA)");
    editSigla_->setToolTip("Abreviação técnica a expandir na transcrição");

    editSignificado_ = new QLineEdit(this);
    editSignificado_->setObjectName("editSignificadoDicionario");
    editSignificado_->setPlaceholderText("Significado (ex: Pressão Arterial)");
    editSignificado_->setToolTip("Forma por extenso da sigla");

    btnAdicionarSigla_ = new QPushButton("Adicionar", this);
    btnAdicionarSigla_->setObjectName("btnAdicionarSigla");

    form->addWidget(editSigla_, 1);
    form->addWidget(editSignificado_, 2);
    form->addWidget(btnAdicionarSigla_);
    layout->addLayout(form);

    listaSiglas_ = new QListWidget(this);
    listaSiglas_->setObjectName("listaSiglas");
    listaSiglas_->setToolTip("Siglas cadastradas no dicionário médico");
    layout->addWidget(listaSiglas_, 1);

    btnRemoverSigla_ = new QPushButton("Remover Selecionada", this);
    btnRemoverSigla_->setObjectName("btnRemoverSigla");
    layout->addWidget(btnRemoverSigla_);

    connect(btnAdicionarSigla_, &QPushButton::clicked, this,
            &PainelConfiguracoes::adicionarSiglaDicionario);
    connect(btnRemoverSigla_, &QPushButton::clicked, this,
            &PainelConfiguracoes::removerSiglaDicionario);

    return tab;
}

// ─── ID-270: aba Privacidade (revogação do perfil de voz) ───────────────────
QWidget* PainelConfiguracoes::createPrivacidadeTab() {
    auto* tab = new QWidget();
    auto* layout = new QVBoxLayout(tab);

    auto* group = new QGroupBox("Dado Biométrico (LGPD art. 11/18)", tab);
    auto* groupLayout = new QVBoxLayout(group);

    auto* aviso =
        new QLabel("O perfil de voz do médico é dado biométrico sensível. Você pode "
                   "revogá-lo a qualquer momento (direito de eliminação, LGPD art. 18, VI).",
                   group);
    aviso->setWordWrap(true);
    groupLayout->addWidget(aviso);

    btnRevogarPerfil_ = new QPushButton("Revogar perfil de voz", group);
    btnRevogarPerfil_->setObjectName("btnRevogarPerfilVoz");
    btnRevogarPerfil_->setToolTip(
        "Apaga permanentemente o template biométrico (RAM + disco). Irreversível.");
    btnRevogarPerfil_->setStyleSheet(
        "background-color: #da4453; color: white; padding: 8px 16px; font-weight: bold;");
    groupLayout->addWidget(btnRevogarPerfil_);

    connect(btnRevogarPerfil_, &QPushButton::clicked, this, &PainelConfiguracoes::revogarPerfilVoz);

    layout->addWidget(group);
    layout->addStretch();
    return tab;
}

void PainelConfiguracoes::recarregarListaSiglas() {
    if (!listaSiglas_ || !dicionario_)
        return;
    listaSiglas_->clear();
    // listarSiglas() devolve só as chaves (a porta não expõe o significado);
    // exibimos a chave — o significado é aplicado internamente pelo motor STT.
    listaSiglas_->addItems(dicionario_->listarSiglas());
}

void PainelConfiguracoes::adicionarSiglaDicionario() {
    const QString sigla = editSigla_->text().trimmed();
    const QString significado = editSignificado_->text().trimmed();
    if (sigla.isEmpty() || significado.isEmpty()) {
        QMessageBox::warning(this, "Campos obrigatórios", "Informe a sigla e o significado.");
        return;
    }

    if (dicionario_->adicionarSigla(sigla, significado)) {
        editSigla_->clear();
        editSignificado_->clear();
        recarregarListaSiglas();
    } else {
        QMessageBox::warning(this, "Não foi possível adicionar",
                             "A sigla foi rejeitada (possível identificador pessoal ou "
                             "falha de escrita). Verifique e tente novamente.");
    }
}

void PainelConfiguracoes::removerSiglaDicionario() {
    auto* item = listaSiglas_->currentItem();
    if (!item) {
        QMessageBox::information(this, "Nenhuma seleção",
                                 "Selecione uma sigla na lista para remover.");
        return;
    }
    if (dicionario_->removerSigla(item->text())) {
        recarregarListaSiglas();
    } else {
        QMessageBox::warning(this, "Falha ao remover",
                             "Não foi possível remover a sigla selecionada.");
    }
}

void PainelConfiguracoes::revogarPerfilVoz() {
    // Dupla confirmação — mesmo padrão do wipe de sessões (ação irreversível).
    const auto r1 =
        QMessageBox::question(this, "Revogar perfil de voz",
                              "Tem certeza? O perfil biométrico será permanentemente revogado.",
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (r1 != QMessageBox::Yes)
        return;

    const auto r2 = QMessageBox::warning(this, "Confirmação final",
                                         "Esta ação é irreversível. Confirmar revogação?",
                                         QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (r2 != QMessageBox::Yes)
        return;

    // W-M3/T6: revogação DUPLA — o perfil de voz do médico agora vive em dois
    // artefatos independentes (LGPD art. 18, VI exige que "revogar" apague TODOS).
    // Braço 1 (legado, ID-270): embedding_medico.enc via GerenciadorEmbeddings.
    //   TODO(W-M5): quando GerenciadorEmbeddings for aposentado, este braço cai —
    //   a revogação passa a ser só RepositorioPerfilVoz::revogar().
    // Braço 2 (novo, W-M3/T3): perfil_voz_medico.enc via RepositorioPerfilVoz.
    // Os dois são acionados incondicionalmente (um falhar não impede o outro —
    // senão um artefato órfão sobreviveria a uma revogação "bem-sucedida").
    const auto resultadoLegado = embeddings_->revogarEmbeddingMedico();
    perfilVoz_->revogar(); // idempotente e fail-secure internamente (sem retorno de erro)

    if (resultadoLegado) {
        QMessageBox::information(this, "Perfil revogado",
                                 "O perfil de voz foi permanentemente removido.");
    } else {
        QMessageBox::warning(this, "Falha parcial na revogação",
                             "O perfil de voz (novo formato) foi removido, mas o artefato "
                             "legado não pôde ser revogado:\n" +
                                 resultadoLegado.error());
    }
}

void PainelConfiguracoes::carregarConfiguracoes() {
    QSettings settings;
    QString tipoPasta = settings.value(SK::kUiTipoPastaSaida, "padrao").toString();
    QString customPath = settings.value(SK::kUiPastaSaida, QDir::homePath()).toString();

    editPastaSaida_->setText(customPath);

    // Máximo de falantes: chave compartilhada com o controle da tela principal
    // (BUG 3). Lê o valor corrente para refletir um ajuste feito na outra tela.
    if (spinMaxFalantes_) {
        spinMaxFalantes_->setValue(
            settings.value(SK::kDiarizacaoMaxFalantes, SK::kDiarizacaoMaxFalantesDefault).toInt());
    }

    // ID-351: acompanhantes na consulta (n_falantes = 2 + acompanhantes)
    if (comboAcompanhantes_) {
        const int nFalantes =
            settings.value(SK::kDiarizacaoNFalantes, SK::kDiarizacaoNFalantesDefault).toInt();
        // clamp: acompanhantes = n_falantes - 2, faixa 0..2
        const int acomp = std::clamp(nFalantes - SK::kDiarizacaoNFalantesMin, 0, 2);
        const int idx = comboAcompanhantes_->findData(acomp);
        comboAcompanhantes_->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    if (tipoPasta == "desktop") {
        radioPastaDesktop_->setChecked(true);
    } else if (tipoPasta == "custom") {
        radioPastaCustom_->setChecked(true);
    } else {
        radioPastaPadrao_->setChecked(true);
    }
    atualizarEstadoPasta();
}

void PainelConfiguracoes::aceitarConfig() {
    QSettings settings;

    QString tipo = "padrao";
    if (radioPastaDesktop_->isChecked())
        tipo = "desktop";
    else if (radioPastaCustom_->isChecked())
        tipo = "custom";

    settings.setValue(SK::kUiTipoPastaSaida, tipo);
    settings.setValue(SK::kUiPastaSaida, editPastaSaida_->text());
    // BUG 1 / espelha ID-286: grava o ID PURO do modelo (Qt::UserRole), não o
    // currentText() decorado ("★ Recomendado: small [CPU ✅]"). O Foundation lê
    // SK::kAiModeloPadrao esperando o id ("small", "large-v3-q5_0") — o rótulo
    // decorado fazia carregar "modelo desconhecido".
    const QString idModelo = comboModelo_->currentData(Qt::UserRole).toString();
    if (!idModelo.isEmpty())
        settings.setValue(SK::kAiModeloPadrao, idModelo);
    if (spinMaxFalantes_) {
        settings.setValue(SK::kDiarizacaoMaxFalantes, spinMaxFalantes_->value());
    }
    // ID-351: gravar n_falantes = 2 + acompanhantes selecionados
    if (comboAcompanhantes_) {
        const int acomp = comboAcompanhantes_->currentData().toInt();
        const int nFalantes = SK::kDiarizacaoNFalantesMin + acomp; // 2, 3 ou 4
        settings.setValue(SK::kDiarizacaoNFalantes, nFalantes);
    }
    accept();
}

void PainelConfiguracoes::atualizarEstadoPasta() {
    bool custom = radioPastaCustom_->isChecked();
    editPastaSaida_->setEnabled(custom);
    btnSelecionarPasta_->setEnabled(custom);
}

void PainelConfiguracoes::detectarMicrofones() {
    comboMicrofone_->addItem("Default (PipeWire)");
}

void PainelConfiguracoes::detectarModelos() {
    popularModelosBaixados();
}

void PainelConfiguracoes::popularModelosBaixados() {
    if (!comboModelo_)
        return;

    comboModelo_->clear();

    // Sem a porta injetada (teste de widget puro) mantém o comportamento legado:
    // lista estática dos modelos Whisper conhecidos, sem filtro de presença.
    if (!download_) {
        // BUG 1: cada item guarda o id puro em Qt::UserRole (fonte da verdade lida
        // por aceitarConfig). O texto pode mudar/decorar sem afetar o que é salvo.
        for (const QString& id : {"tiny", "base", "small", "medium", "large-v3"})
            comboModelo_->addItem(id, id);
        if (btnAbrirAssistenteModelos_)
            btnAbrirAssistenteModelos_->hide();
        return;
    }

    QStringList baixados;
    for (const QString& nome : download_->listarModelosDisponiveis()) {
        if (download_->modeloPresente(nome))
            baixados << nome;
    }

    if (baixados.isEmpty()) {
        // BUG 2 (decisão do líder): item único DESABILITADO + botão do assistente.
        comboModelo_->addItem("(nenhum modelo baixado - use o assistente)");
        if (auto* model = qobject_cast<QStandardItemModel*>(comboModelo_->model())) {
            if (QStandardItem* item = model->item(0)) {
                item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
            }
        }
        if (btnAbrirAssistenteModelos_)
            btnAbrirAssistenteModelos_->show();
        return;
    }

    // BUG 1: id puro também no Qt::UserRole (não só no texto) — aceitarConfig grava
    // currentData(UserRole). Aqui texto e id coincidem (lista não-decorada), mas a
    // fonte da verdade é explícita para resistir a futura decoração do rótulo.
    for (const QString& id : baixados)
        comboModelo_->addItem(id, id);
    if (btnAbrirAssistenteModelos_)
        btnAbrirAssistenteModelos_->hide();

    // Seleciona o modelo salvo se estiver baixado; senão cai no primeiro baixado
    // (nunca deixa a seleção apontando para um modelo ausente). Casa pelo id puro
    // (Qt::UserRole), não pelo texto.
    const QString salvo = QSettings().value(SK::kAiModeloPadrao).toString();
    const int idx = comboModelo_->findData(salvo, Qt::UserRole);
    comboModelo_->setCurrentIndex(idx >= 0 ? idx : 0);
}

void PainelConfiguracoes::abrirAssistenteModelos() {
    // Reabre o assistente de configuração (página de modelos) reusando a porta de
    // download já injetada (sem instanciar Backend extra). Após fechar, re-detecta.
    SetupWizard wizard(this, nullptr, download_);
    wizard.exec();
    popularModelosBaixados();
}

void PainelConfiguracoes::selecionarPasta() {
    QString pasta =
        QFileDialog::getExistingDirectory(this, "Selecionar pasta", editPastaSaida_->text());
    if (!pasta.isEmpty())
        editPastaSaida_->setText(pasta);
}

QString PainelConfiguracoes::getMicrofone() const {
    return comboMicrofone_->currentText();
}
QString PainelConfiguracoes::getModelo() const {
    return comboModelo_->currentText();
}

QString PainelConfiguracoes::getPastaSaida() const {
    if (radioPastaDesktop_->isChecked()) {
        return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    } else if (radioPastaCustom_->isChecked()) {
        return editPastaSaida_->text();
    }
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}
