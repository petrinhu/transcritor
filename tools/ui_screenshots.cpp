// tools/ui_screenshots.cpp
//
// Harness de CAPTURA DE TELAS (não é teste) — renderiza as principais telas da
// UI com dados FICTÍCIOS realistas e salva PNGs em docs/ui_review/ para revisão
// VISUAL do design pelo líder (gate de release). Roda headless via
// QT_QPA_PLATFORM=offscreen (mesmo mecanismo dos testes, ID-252).
//
// LGPD: TODOS os dados aqui são fictícios óbvios (Dr. House, Maria Exemplo etc.).
// Nada de PII real entra neste arquivo.
//
// Cada tela é capturada de forma RESILIENTE: uma falha numa tela não derruba o
// harness — registra o motivo e segue para a próxima (objetivo = máximo de telas).

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QPixmap>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <cmath>
#include <functional>
#include <vector>

#include "foundation/IDispositivosAudio.hpp"
#include "foundation/IDownloadModelos.hpp"
#include "foundation/segmento_transcricao.hpp"
#include "utils/theme_manager.hpp"

#include "../src/frontend/controle_max_falantes.hpp"
#include "../src/frontend/mini_painel.hpp"
#include "frontend/dialogo_revisao_falantes.hpp"
#include "frontend/dialogo_sessao.hpp"
#include "frontend/janela_ajuda.hpp"
#include "frontend/janela_principal.hpp"
#include "frontend/lista_falantes.hpp"
#include "frontend/painel_configuracoes.hpp"
#include "frontend/preview_audio.hpp"
#include "frontend/setup_wizard.hpp"

namespace {

QString gDir; // docs/ui_review absoluto
int gOk = 0;
int gFail = 0;

// Força o widget a montar layout e processar a fila de eventos antes do grab.
void assentar(QWidget* w) {
    w->show();
    QApplication::processEvents();
    QApplication::sendPostedEvents();
    QApplication::processEvents();
}

// Captura um widget já populado. Retorna true se salvou um PNG não-vazio.
bool capturar(QWidget* w, const QString& arquivo, const QString& descricao) {
    assentar(w);
    const QPixmap pm = w->grab();
    const QString caminho = gDir + "/" + arquivo;
    const bool ok = !pm.isNull() && pm.width() > 1 && pm.height() > 1 && pm.save(caminho, "PNG");
    if (ok) {
        const qint64 kb = QFileInfo(caminho).size() / 1024;
        qInfo().noquote() << QString("  [OK]   %1 (%2x%3, %4 KB) — %5")
                                 .arg(arquivo)
                                 .arg(pm.width())
                                 .arg(pm.height())
                                 .arg(kb)
                                 .arg(descricao);
        ++gOk;
    } else {
        qWarning().noquote() << QString("  [FAIL] %1 — grab/save falhou").arg(arquivo);
        ++gFail;
    }
    return ok;
}

// Envelope resiliente: roda `fn` sob try/catch; uma tela quebrada não derruba o harness.
void tela(const QString& nome, const std::function<void()>& fn) {
    qInfo().noquote() << "- " << nome;
    try {
        fn();
    } catch (const std::exception& e) {
        qWarning().noquote() << QString("  [SKIP] %1 — exceção: %2").arg(nome, e.what());
        ++gFail;
    } catch (...) {
        qWarning().noquote() << QString("  [SKIP] %1 — exceção desconhecida").arg(nome);
        ++gFail;
    }
}

// ── Dados de exemplo (fictícios) ─────────────────────────────────────────────

QVector<SegmentoTranscricao> segmentosExemplo() {
    // Consulta clínica fictícia. ts_ms crescente a partir de um instante fixo.
    const int64_t t0 = QDateTime(QDate(2026, 6, 15), QTime(14, 30, 0)).toMSecsSinceEpoch();
    auto seg = [&](int dt_s, const QString& fid, const QString& txt, float c) {
        return SegmentoTranscricao{t0 + int64_t(dt_s) * 1000, fid, txt, c};
    };
    return {
        seg(0, "MEDICO", "Bom dia, dona Maria. O que a trouxe à consulta hoje?", 0.98f),
        seg(6, "PACIENTE_1", "Doutor, estou com uma dor no peito que aperta quando subo escada.",
            0.94f),
        seg(15, "MEDICO",
            "Entendi. Há quanto tempo? A dor irradia para o braço ou para a mandíbula?", 0.97f),
        seg(24, "PACIENTE_1", "Começou faz umas duas semanas. Vai um pouco pro braço esquerdo.",
            0.92f),
        seg(33, "ACOMPANHANTE",
            "Ela também tem se cansado muito, doutor. Antes caminhava sem problema.", 0.90f),
        seg(41, "MEDICO",
            "Vamos medir a pressão e pedir um eletrocardiograma. Pressão 140 por 90, "
            "ausculta cardíaca com ritmo regular, sem sopros.",
            0.96f),
    };
}

QMap<QString, QString> aliasesExemplo() {
    QMap<QString, QString> a;
    a["MEDICO"] = "Dr. House";
    a["PACIENTE_1"] = "Maria Exemplo";
    a["ACOMPANHANTE"] = "Acompanhante (filho)";
    return a;
}

// ── Telas ────────────────────────────────────────────────────────────────────

// JanelaPrincipal nos dois temas. Usa o ctor legado (monta AppBootstrap; pode
// degradar sem keyring, mas a UI renderiza). Injeta os dados via onSessaoCarregada
// (slot público) — popula editor de transcrição + ListaFalantes de uma vez.
void capturarJanelaPrincipal() {
    auto render = [&](ThemeManager::Theme tema, const QString& arquivo, const QString& desc) {
        auto* jp =
            new JanelaPrincipal(static_cast<QWidget*>(nullptr)); // ctor legado (owned AppBootstrap)
        jp->resize(1100, 720);
        assentar(jp);

        // A janela cria seu próprio ThemeManager (default Auto). Aplicamos o tema
        // DEPOIS de montar, sobrescrevendo o stylesheet global do app via um
        // ThemeManager local — assim a captura reflete o tema pedido.
        ThemeManager tm;
        tm.setTheme(tema);
        assentar(jp);

        // Injeta a sessão fictícia via meta-object (slot privado, invocado por nome):
        // popula editor de transcrição + ListaFalantes de uma vez.
        using VetSeg = QVector<SegmentoTranscricao>;
        using MapAlias = QMap<QString, QString>;
        const bool injetou = QMetaObject::invokeMethod(
            jp, "onSessaoCarregada", Qt::DirectConnection, Q_ARG(VetSeg, segmentosExemplo()),
            Q_ARG(MapAlias, aliasesExemplo()));
        if (!injetou)
            qWarning().noquote() << "  [WARN] onSessaoCarregada não invocado (assinatura?)";
        capturar(jp, arquivo, desc);
        delete jp;
    };

    tela("JanelaPrincipal (tema claro)", [&] {
        render(ThemeManager::Theme::Light, "01_janela_principal_claro.png",
               "Tela principal — transcrição clínica + lista de falantes (claro)");
    });
    tela("JanelaPrincipal (tema escuro)", [&] {
        render(ThemeManager::Theme::Dark, "02_janela_principal_escuro.png",
               "Tela principal — transcrição clínica + lista de falantes (escuro)");
    });
}

// Sub-widgets isolados — fallback garantido (não dependem de bootstrap/keyring).
void capturarSubWidgets() {
    tela("ListaFalantes (populada)", [&] {
        auto* lf = new ListaFalantes();
        lf->resize(280, 220);
        lf->adicionarFalante("MEDICO", "Dr. House", QColor("#2e7d32"));
        lf->adicionarFalante("PACIENTE_1", "Maria Exemplo", QColor("#1565c0"));
        lf->adicionarFalante("ACOMPANHANTE", "Acompanhante (filho)", QColor("#c62828"));
        lf->setFalanteAtivo("PACIENTE_1");
        capturar(lf, "03_lista_falantes.png",
                 "ListaFalantes — médico + paciente + acompanhante (falante ativo realçado)");
        delete lf;
    });

    tela("ControleMaxFalantes", [&] {
        auto* c = new ControleMaxFalantes();
        c->resize(240, 48);
        capturar(c, "04_controle_max_falantes.png", "Controle do máximo de falantes (spinbox)");
        delete c;
    });

    tela("PreviewAudio", [&] {
        auto* p = new PreviewAudio();
        p->resize(640, 160);
        // Onda fictícia (senóide ruidosa) para o preview não ficar vazio.
        std::vector<int16_t> pcm;
        pcm.reserve(16000);
        for (int i = 0; i < 16000; ++i) {
            const double s = std::sin(i * 0.05) * 0.6 + std::sin(i * 0.013) * 0.3;
            pcm.push_back(int16_t(s * 12000));
        }
        p->atualizarFormaDeOnda(pcm);
        capturar(p, "05_preview_audio.png", "PreviewAudio — waveform com sinal de exemplo");
        delete p;
    });

    tela("MiniPainel", [&] {
        auto* m = new MiniPainel();
        m->resize(280, 120);
        m->atualizarStatus("Gravando…");
        m->atualizarVolume(0.65f);
        m->setGravando(true);
        capturar(m, "06_mini_painel.png", "MiniPainel flutuante (modo discreto, gravando)");
        delete m;
    });
}

void capturarSetupWizard() {
    tela("SetupWizard", [&] {
        // Portas nullptr → o wizard age como composition root local (cria concretos
        // de áudio/download). Sem hardware, os combos ficam vazios mas a página renderiza.
        auto* w = new SetupWizard(nullptr, nullptr, nullptr);
        w->resize(640, 480);
        assentar(w);

        // Captura a página corrente (welcome) e depois caminha pelas próximas.
        const QList<int> ids = w->pageIds();
        const char* nomes[] = {"welcome", "audio", "modelo_stt", "diarizacao", "finish"};
        int n = 0;
        for (int id : ids) {
            w->setStartId(id);
            w->restart();
            assentar(w);
            const QString suffix = (n < 5) ? QString(nomes[n]) : QString::number(id);
            capturar(w,
                     QString("07_setup_wizard_%1_%2.png").arg(n + 1, 2, 10, QChar('0')).arg(suffix),
                     QString("SetupWizard — página %1").arg(suffix));
            ++n;
        }
        delete w;
    });
}

void capturarPainelConfiguracoes() {
    tela("PainelConfiguracoes (abas)", [&] {
        // Portas nullptr → o painel cria fallbacks próprios (dicionário/embeddings).
        // Combo de modelo cai no comportamento legado (lista estática) sem download_.
        auto* pc = new PainelConfiguracoes(nullptr, nullptr, nullptr, nullptr);
        pc->resize(720, 560);
        assentar(pc);

        auto* tabs = pc->findChild<QTabWidget*>();
        if (!tabs) {
            capturar(pc, "08_painel_config.png", "PainelConfiguracoes (sem QTabWidget localizado)");
            delete pc;
            return;
        }
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            assentar(pc);
            QString aba = tabs->tabText(i);
            aba.replace(QRegularExpression("[^A-Za-z0-9]"), "_");
            capturar(pc,
                     QString("08_painel_config_%1_%2.png")
                         .arg(i + 1, 2, 10, QChar('0'))
                         .arg(aba.toLower()),
                     QString("PainelConfiguracoes — aba '%1'").arg(tabs->tabText(i)));
        }
        delete pc;
    });
}

void capturarDialogoRevisaoFalantes() {
    tela("DialogoRevisaoFalantes (gate 293b)", [&] {
        const QStringList pendentes{"PACIENTE_1", "PACIENTE_2"};
        QMap<QString, QString> aliases;
        aliases["PACIENTE_1"] = "Paciente 1"; // rótulo genérico pendente
        aliases["PACIENTE_2"] = "Paciente 2";
        auto* d = new DialogoRevisaoFalantes(pendentes, aliases);
        d->resize(560, 360);
        capturar(d, "09_dialogo_revisao_falantes.png",
                 "Gate de revisão nominal no export — falantes pendentes (PACIENTE_1/2)");
        delete d;
    });
}

void capturarDialogoSessao() {
    tela("DialogoSessao", [&] {
        const QStringList sessoes{
            "Consulta — 15/06/2026 14:30",
            "Retorno cardiológico — 12/06/2026 09:15",
            "Avaliação inicial — 08/06/2026 16:40",
        };
        auto* d = new DialogoSessao(sessoes);
        d->resize(480, 320);
        capturar(d, "10_dialogo_sessao.png",
                 "DialogoSessao — nova sessão ou continuar (3 sessões de exemplo)");
        delete d;
    });
}

void capturarJanelaAjuda() {
    tela("JanelaAjuda", [&] {
        auto* a = new JanelaAjuda();
        a->resize(720, 560);
        capturar(a, "11_janela_ajuda.png", "JanelaAjuda — visualizador interno do README");
        delete a;
    });
}

} // namespace

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    app.setApplicationName("Voice Medical Transcriber");
    app.setOrganizationName("Dr. Petrus Silva Costa");
    app.setStyle(QStyleFactory::create("Fusion"));

    // Diretório de saída: <source>/docs/ui_review. Passado como argv[1] pelo CMake.
    // O .qrc (estilos Breeze, ícones) é compilado em transcritor_core (static lib).
    // Sem uma referência explícita, o linker pode descartar o objeto de registro
    // dos recursos → :/styles/breeze_*.qss não carrega e o tema não aplica.
    Q_INIT_RESOURCE(resources);

    gDir = (argc > 1) ? QString::fromLocal8Bit(argv[1])
                      : QDir::current().absoluteFilePath("docs/ui_review");
    QDir().mkpath(gDir);

    qInfo().noquote() << "== Harness de screenshots da UI ==";
    qInfo().noquote() << "Saída:" << gDir;

    capturarJanelaPrincipal();

    // A JanelaPrincipal escura deixou o stylesheet global escuro. As telas a
    // seguir são capturadas no tema CLARO (padrão) — restaura antes de prosseguir.
    {
        ThemeManager tm;
        tm.setTheme(ThemeManager::Theme::Light);
        QApplication::processEvents();
    }

    capturarSetupWizard();
    capturarPainelConfiguracoes();
    capturarDialogoRevisaoFalantes();
    capturarDialogoSessao();
    capturarJanelaAjuda();
    capturarSubWidgets();

    qInfo().noquote()
        << QString("== Concluído: %1 PNG(s) OK, %2 falha(s)/skip ==").arg(gOk).arg(gFail);
    return 0; // sempre 0: é ferramenta de captura, não suíte de teste
}
