#include "app/app_bootstrap.hpp"

#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QString>

#include <openssl/crypto.h>

#include "utils/settings_keys.hpp"

// Concretos do composition root — incluídos só aqui (não vazam no header público).
#include "backend/EngineRegistry.hpp"
#include "backend/gerenciador_banco.hpp"
#include "backend/motor_faster_whisper.hpp"
#include "backend/motor_sherpa_whisper.hpp"
#include "backend/motor_whisper.hpp"
#include "backend/resolvedor_chave_mestra.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/foundation.hpp"
#include "foundation/secure_memory.hpp"
#include "middleware/alias_map_lru_cache.hpp"
#include "middleware/gerenciador_dicionario.hpp"
#include "utils/criptografia.hpp"
#include "utils/formatador_json.hpp"
#include "utils/formatador_markdown.hpp"
#include "utils/formatador_pdf.hpp"
#include "utils/formatador_srt.hpp"
#include "utils/formatador_txt.hpp"
#include "utils/iformatador.hpp"

/**
 * @brief Estado do composition root. Tudo aqui é OWNED pelo AppBootstrap.
 *
 * Ordem de declaração = ordem de destruição reversa. A Foundation referencia o
 * banco (via setRepositorioSegmentos/setAliasCache) e o aliasLRU referencia o
 * banco; portanto o banco precisa sobreviver a ambos. Como o AppBootstrap inteiro
 * tem o tempo de vida do processo (declarado em main antes da janela), a ordem
 * relativa interna não causa use-after-free em runtime — mas declaramos banco
 * antes de aliasLRU e Foundation para que a destruição (Foundation → aliasLRU →
 * banco) respeite as dependências.
 */
struct AppBootstrap::Impl {
    std::unique_ptr<GerenciadorBanco> banco_;    // IRepositorioSessao/Segmentos/AliasMap
    std::unique_ptr<AliasMapLRUCache> aliasLRU_; // cache sobre o banco
    std::unique_ptr<EngineRegistry> engineRegistry_;
    std::unique_ptr<Foundation> foundation_;
    std::unique_ptr<IGerenciadorDicionario> dicionario_;
    std::unique_ptr<Criptografia> criptoBkp_; // backup cifrado (mesma chave-mestra)

    std::map<int, std::unique_ptr<IFormatador>> formatadores_;

    bool montado_ = false; // idempotência de montar()
    bool bancoOk_ = false; // resultado da abertura do banco
};

namespace {

// ID-288/F5 — migração de QSettings legado no boot (padrão read-after-write, ID-169).
//
// O motor de diarização default mudou de "ecapa" (caminho legado DEPRECADO,
// estruturalmente quebrado) para "pyannote" (CAM++ advanced via ONNX C++). Quem
// usou o app com o default antigo tem "diarizacao/motor" = "ecapa" gravado em
// QSettings — esse valor "fixaria" o usuário no caminho morto mesmo após o
// upgrade. Reescrevemos "ecapa" → "pyannote", idempotente:
//   - só toca a chave se o valor atual for EXATAMENTE "ecapa" (case-insensitive);
//   - read-after-write: confirma a gravação antes de seguir (não apaga nada, mas
//     garante que o sync persistiu — coerência com o idioma ID-169);
//   - como os únicos valores válidos são "ecapa"/"pyannote" e "ecapa" está sendo
//     deprecado, migrar "ecapa" → "pyannote" é seguro (não há escolha legítima a
//     preservar). Ausência da chave = já usa o novo default "pyannote", no-op.
//
// Bônus idempotente (sub-tarefa D): remove o .onnx legado órfão se existir. O
// antigo ecapa-tdnn.onnx (speechbrain) é INCOMPATÍVEL com o novo pipeline; o id
// novo "diarizacao" tem path próprio (diarizacao.onnx) e pin sha distinto, então
// o arquivo velho nunca mais é lido — é só lixo ocupando disco. Operação trivial
// e segura (QFile::remove no path canônico); falha de remoção é inofensiva.
void migrarDiarizacaoMotor() {
    QSettings settings;

    const QString atual = settings.value(SK::kDiarizacaoMotor).toString();
    if (atual.compare(QStringLiteral("ecapa"), Qt::CaseInsensitive) == 0) {
        settings.setValue(SK::kDiarizacaoMotor, QStringLiteral("pyannote"));
        settings.sync(); // força a persistência antes do read-after-write
        const QString verif = settings.value(SK::kDiarizacaoMotor).toString();
        if (verif.compare(QStringLiteral("pyannote"), Qt::CaseInsensitive) != 0) {
            qWarning() << "AppBootstrap: migração diarizacao/motor (ecapa→pyannote) "
                          "não persistiu (read-after-write falhou) — valor atual:"
                       << verif;
        } else {
            qInfo() << "AppBootstrap: diarizacao/motor migrado de 'ecapa' (legado "
                       "deprecado) para 'pyannote' (ID-288/F5).";
        }
    }

    // Limpeza do .onnx legado órfão (incompatível com o novo pipeline).
    const QString legado = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                           "/models/ecapa-tdnn.onnx";
    if (QFile::exists(legado)) {
        if (QFile::remove(legado))
            qInfo() << "AppBootstrap: removido modelo legado órfão" << legado
                    << "(ID-288/F5 — incompatível com o pipeline atual).";
        // Falha de remoção é inofensiva: o arquivo nunca mais é lido (path/id novos).
    }
}

} // namespace

AppBootstrap::AppBootstrap() : pimpl_(std::make_unique<Impl>()) {}
AppBootstrap::~AppBootstrap() = default;

bool AppBootstrap::montar() {
    // Idempotência: a segunda chamada é no-op seguro (não recria nada).
    if (pimpl_->montado_)
        return pimpl_->bancoOk_;
    pimpl_->montado_ = true;

    // ID-288/F5: migra QSettings legados ANTES de inicializar a Foundation (que lê
    // diarizacao/motor para escolher o motor de diarização). Padrão ID-169.
    migrarDiarizacaoMotor();

    // ── Foundation + engines STT ──────────────────────────────────────────────
    // parent = nullptr: o unique_ptr deste Impl é o dono (antes era a janela).
    pimpl_->foundation_ = std::make_unique<Foundation>(nullptr);

    // ID-130/235: registrar engines antes de inicializar() e congelar o registry.
    pimpl_->engineRegistry_ = std::make_unique<EngineRegistry>();
    pimpl_->engineRegistry_->registrar(
        "whisper",
        EngineMetadata{.nomeDisplay = "Whisper.cpp",
                       .idiomas = {"pt", "pt-BR", "*"},
                       .vramMinMB = 0,
                       .descricao =
                           "OpenAI Whisper via whisper.cpp — engine padrão, suporte GPU/CPU"},
        []() { return std::make_unique<MotorWhisper>(); });
    pimpl_->engineRegistry_->registrar(
        "faster-whisper",
        EngineMetadata{.nomeDisplay = "Faster-Whisper (CTranslate2)",
                       .idiomas = {"pt", "pt-BR", "*"},
                       .vramMinMB = 0,
                       .descricao = "Whisper via CTranslate2 — até 4× mais rápido, CPU-only INT8"},
        []() { return std::make_unique<MotorFasterWhisper>(); });
    // R1.3: sherpa-onnx (Whisper large-v3 ONNX CUDA). Registrado SÓ quando compilado
    // (HAS_SHERPA_ONNX) — C4: não oferecer um engine não-compilado, que transcreveria
    // vazio em silêncio. A consulta de capacidade é compile-time
    // (MotorSherpaWhisper::compiladoComSherpa()).
    if (MotorSherpaWhisper::compiladoComSherpa()) {
        pimpl_->engineRegistry_->registrar(
            "whisper-sherpa",
            EngineMetadata{.nomeDisplay = "Whisper large-v3 ONNX (sherpa-onnx, CUDA)",
                           .idiomas = {"pt", "pt-BR", "*"},
                           .vramMinMB = 3800,
                           .descricao = "Whisper large-v3 ONNX INT8 via sherpa-onnx (k2-fsa) "
                                        "sobre onnxruntime CUDA — STT na GPU (RTF ~0.2-0.33)"},
            []() { return std::make_unique<MotorSherpaWhisper>(); });
    }
    pimpl_->engineRegistry_->freeze();

    // ID-232: wiring por parâmetro. O banco SQLite só é aberto MAIS ABAIXO (a
    // chave-mestra do keystore precisa ser resolvida antes), então repo/aliasCache
    // entram como nullptr aqui e o wiring de persistência é completado após a
    // abertura do banco. O factory já existe e entra agora.
    pimpl_->foundation_->inicializar(pimpl_->engineRegistry_.get(),
                                     /*repo=*/nullptr,
                                     /*aliasCache=*/nullptr);

    // ── Dicionário (Middleware via porta) ──────────────────────────────────────
    pimpl_->dicionario_ = std::make_unique<GerenciadorDicionario>(nullptr);

    // ── Formatadores de exportação ─────────────────────────────────────────────
    pimpl_->formatadores_[0] = std::make_unique<FormatadorMarkdown>();
    pimpl_->formatadores_[1] = std::make_unique<FormatadorSRT>();
    pimpl_->formatadores_[2] = std::make_unique<FormatadorTXT>();
    pimpl_->formatadores_[3] = std::make_unique<FormatadorJSON>();
    pimpl_->formatadores_[4] = std::make_unique<FormatadorPDF>();

    // ── Criptografia de backup ─────────────────────────────────────────────────
    pimpl_->criptoBkp_ = std::make_unique<Criptografia>();

    // ── Chave-mestra (keystore do SO) + banco SQLite cifrado ───────────────────
    // ID-144/ID-169: chave-mestra resolvida do keystore do SO (migra do QSettings
    // legado na 1ª vez). Não há chave aleatória gravada em texto claro.
    QString bkpChave = ChaveMestra::doProcesso();
    if (bkpChave.isEmpty())
        qCritical() << "AppBootstrap: chave-mestra indisponível (keyring fora?) —"
                    << "backup e banco ficarão inacessíveis nesta sessão";

    // ID-231: borda QString→SecureString para o backup. NÃO destruímos bkpChave
    // aqui — abrirBanco() ainda a consome como senha (QString). Zeramos ao fim.
    {
        QByteArray bkpUtf8 = bkpChave.toUtf8();
        pimpl_->criptoBkp_->setChaveMestre(
            SecureString(bkpUtf8.constData(), static_cast<size_t>(bkpUtf8.size())));
        if (!bkpUtf8.isEmpty())
            OPENSSL_cleanse(bkpUtf8.data(), static_cast<size_t>(bkpUtf8.size()));
    }

    // ID-150: abrir banco SQLite cifrado (chave-mestra = senha Argon2id → KEK).
    pimpl_->banco_ = std::make_unique<GerenciadorBanco>(nullptr, nullptr);
    const QString dbPath =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/transcricoes.db";
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));

    // ID-118: abrirBanco retorna std::expected<void, ErroDb>; loga a causa tipada.
    if (auto r = pimpl_->banco_->abrirBanco(dbPath, bkpChave); !r) {
        qCritical() << "AppBootstrap: falha ao abrir banco em" << dbPath << "(erro"
                    << static_cast<int>(r.error()) << ")";
        pimpl_->bancoOk_ = false;
    } else {
        // AliasMapLRUCache: cache em memória sobre IRepositorioAliasMap (o banco).
        pimpl_->aliasLRU_ = std::make_unique<AliasMapLRUCache>(pimpl_->banco_.get());
        // ID-232: wiring de persistência completado APÓS a abertura do banco (o banco
        // depende da chave-mestra resolvida acima, posterior a inicializar()). Os
        // setters estão [[deprecated]] mas seguem corretos para esta fase tardia;
        // suprimimos o warning neste ponto de uso legítimo do composition root.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
        pimpl_->foundation_->setRepositorioSegmentos(pimpl_->banco_.get());
        pimpl_->foundation_->setAliasCache(pimpl_->aliasLRU_.get());
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
        pimpl_->bancoOk_ = true;
    }

    // ID-182/231: a chave-mestra (QString) cumpriu seu papel (setChaveMestre +
    // abrirBanco); zerar o buffer antes de sair do escopo — QString não é
    // auto-zerável. Não fica residente no AppBootstrap.
    if (!bkpChave.isEmpty())
        OPENSSL_cleanse(bkpChave.data(), static_cast<size_t>(bkpChave.size()) * sizeof(QChar));

    return pimpl_->bancoOk_;
}

bool AppBootstrap::ok() const {
    return pimpl_->bancoOk_;
}

IFoundation* AppBootstrap::foundation() const {
    return pimpl_->foundation_.get();
}
IRepositorioSessao* AppBootstrap::repoSessao() const {
    return pimpl_->banco_.get();
}
IAliasMapCache* AppBootstrap::aliasCache() const {
    return pimpl_->aliasLRU_.get();
}
IGerenciadorDicionario* AppBootstrap::dicionario() const {
    return pimpl_->dicionario_.get();
}
ICriptografia* AppBootstrap::criptoBackup() const {
    return pimpl_->criptoBkp_.get();
}

std::map<int, std::unique_ptr<IFormatador>>& AppBootstrap::formatadores() {
    return pimpl_->formatadores_;
}
