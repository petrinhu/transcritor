#include "frontend/dialogo_modelo_gpu.hpp"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace {
// MB → "X.Y GB" com 1 casa (catálogo/VRAM são da ordem de GB; "GB" é o que o
// médico entende, não "MB"). vram_mb <= 0 (sem GPU) é tratado pelo chamador.
QString paraGB(int mb) {
    return QString::number(mb / 1024.0, 'f', 1) + " GB";
}
} // namespace

QString DialogoModeloGpu::mensagem(const QString& nomeModelo, int modeloMb, int vramMb,
                                   MotorWhisper::AjusteModelo ajuste) {
    const QString tamanho = paraGB(modeloMb);

    if (ajuste == MotorWhisper::AjusteModelo::NaoCabe && vramMb <= 0) {
        // Sem GPU detectada: não há VRAM para citar.
        return QObject::tr("O modelo %1 (~%2) precisa rodar na CPU: nenhuma GPU "
                           "compatível foi detectada nesta máquina.")
            .arg(nomeModelo, tamanho);
    }

    const QString vram = paraGB(vramMb);
    if (ajuste == MotorWhisper::AjusteModelo::NaoCabe) {
        return QObject::tr("O modelo %1 (~%2) é maior do que a memória da sua GPU "
                           "(%3 de VRAM) e não cabe nela. Como deseja prosseguir?")
            .arg(nomeModelo, tamanho, vram);
    }
    // PrecisaCpu: o modelo cabe, mas o overhead de inferência estouraria a VRAM.
    return QObject::tr("O modelo %1 (~%2) não cabe na sua GPU (%3 de VRAM) junto "
                       "com a memória que a transcrição precisa. Como deseja prosseguir?")
        .arg(nomeModelo, tamanho, vram);
}

DialogoModeloGpu::DialogoModeloGpu(const QString& nomeModelo, int modeloMb, int vramMb,
                                   MotorWhisper::AjusteModelo ajuste, QWidget* parent)
    : QDialog(parent) {
    setObjectName("dialogoModeloGpu");
    setWindowTitle(tr("Modelo não cabe na GPU"));
    setModal(true);

    auto* layout = new QVBoxLayout(this);

    // Cabeçalho: ícone de aviso + título curto (acessível: o QLabel descreve).
    auto* titulo = new QLabel(tr("<b>O modelo selecionado não cabe na GPU</b>"), this);
    titulo->setObjectName("tituloModeloGpu");
    layout->addWidget(titulo);

    auto* corpo = new QLabel(mensagem(nomeModelo, modeloMb, vramMb, ajuste), this);
    corpo->setObjectName("mensagemModeloGpu");
    corpo->setWordWrap(true);
    corpo->setAccessibleName(tr("Aviso de modelo incompatível com a GPU"));
    layout->addWidget(corpo);

    // Três escolhas. QDialogButtonBox dá Tab order e papel de AT corretos.
    auto* botoes = new QDialogButtonBox(this);

    // ID-306 fix: "nunca beco sem saída". O usuário SEMPRE pode forçar a GPU — a
    // estimativa de VRAM é conservadora (não conta o flash_attn da v1.8.6, que
    // reduz ~6x o compute buffer) e dupla-conta o modelo já carregado. Esta é a
    // 1ª opção e o default; se faltar memória de fato, o ggml avisa.
    auto* btnGpu = botoes->addButton(tr("Usar a GPU assim mesmo"), QDialogButtonBox::AcceptRole);
    btnGpu->setObjectName("botaoUsarGpu");
    btnGpu->setToolTip(tr("Grava na placa de vídeo mesmo com o aviso de VRAM. Mais "
                          "rápido; o modelo pode caber apesar do aviso."));

    auto* btnCpu = botoes->addButton(tr("Usar na CPU (mais lento)"), QDialogButtonBox::AcceptRole);
    btnCpu->setObjectName("botaoUsarCpu");
    btnCpu->setToolTip(tr("Transcreve usando o processador. Funciona em qualquer "
                          "máquina, mas é mais lento que a GPU."));

    auto* btnTrocar =
        botoes->addButton(tr("Trocar por modelo menor"), QDialogButtonBox::ActionRole);
    btnTrocar->setObjectName("botaoTrocarModelo");
    btnTrocar->setToolTip(tr("Abre as configurações de modelos para escolher um "
                             "modelo que caiba na sua GPU."));

    auto* btnCancelar = botoes->addButton(QDialogButtonBox::Cancel);
    btnCancelar->setObjectName("botaoCancelar");
    btnCancelar->setText(tr("Cancelar"));

    // Default = CPU: é o caminho seguro que de fato grava (o backend já cai pra CPU
    // sozinho se o médico não interagir; aqui só tornamos a escolha explícita).
    btnGpu->setDefault(true);

    layout->addWidget(botoes);

    connect(btnGpu, &QPushButton::clicked, this, [this]() {
        escolha_ = Escolha::UsarGpuMesmoAssim;
        accept();
    });
    connect(btnCpu, &QPushButton::clicked, this, [this]() {
        escolha_ = Escolha::UsarCpu;
        accept();
    });
    connect(btnTrocar, &QPushButton::clicked, this, [this]() {
        escolha_ = Escolha::TrocarModelo;
        accept(); // fecha o diálogo; a janela abre Configurações e NÃO grava.
    });
    connect(btnCancelar, &QPushButton::clicked, this, [this]() {
        escolha_ = Escolha::Cancelar;
        reject();
    });
}
