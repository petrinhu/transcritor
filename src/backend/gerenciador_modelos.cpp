#include "backend/gerenciador_modelos.hpp"
#include "backend/model_checksum.hpp"
#include "backend/motor_sherpa_whisper.hpp" // R1.3/C4: capacidade compile-time (HAS_SHERPA_ONNX)
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <optional>

// ============================================================
// Estruturas internas (PIMPL)
// ============================================================

struct InfoModelo {
    QString nome;
    QString url;
    QString caminhoTemp;  // .part durante download
    QString caminhoFinal; // nome correto ao finalizar
    qint64 tamanhoTotal = 0;
    qint64 jaBaixado = 0;
    bool downloadResumivel = false;
    int tentativasRestantes = 10;
    // Bandwidth: bytes por segundo, 0 = ilimitado
    int bandwidthKbps = 0;
};

class WorkerValidacao;

// ============================================================
// Impl — estado do gerenciador
// ============================================================

struct GerenciadorModelos::Impl {
    QString diretorioModelos;
    QString arquivoHashesLocais; // ~/.config/voice-medical-transcriber/models/.hashes
    std::vector<QString> modelosDisponiveis;
    QPointer<QNetworkAccessManager> manager;

    // Download em curso
    InfoModelo info;
    QPointer<QNetworkReply> reply;
    QFile arquivoTemp;
    bool downloadEmProgresso = false;
    bool cancelado = false;

    // Validação em thread separada
    QPointer<QThread> threadValidacao;
    QString caminhoValidacao;
    QString hashEsperadoValidacao;

    // Bandwidth global (KB/s, 0 = ilimitado)
    int bandwidthGlobalKbps = 0;

    // diretorioModelos na init list (useInitializationList): é o 1º membro declarado;
    // arquivoHashesLocais depende dele e fica no corpo (declarado depois, ordem segura).
    Impl()
        : diretorioModelos(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                           "/models") {
        arquivoHashesLocais = diretorioModelos + "/.hashes";

        QDir().mkpath(diretorioModelos);

        // ID-288/F5: id do modelo de diarização renomeado "ecapa-tdnn" → "diarizacao"
        // (id neutro, purpose-based). O artefato agora é o CAM++ advanced (3D-Speaker,
        // Apache-2.0, dim 192) — vide urlParaModelo()/ModelChecksum.
        //
        // R1.2: modelos ONNX do sherpa-onnx. O Whisper large-v3 ONNX (tarball que
        // expande em encoder+decoder+tokens) é representado como 3 ids próprios —
        // cada arquivo final tem seu SHA-256 pinado (ModelChecksum). O segmentador
        // pyannote-segmentation-3.0 resolve o ID-308. Os ggml-*.bin permanecem
        // (whisper.cpp/Vulkan ainda os usa) — o catálogo CRESCE, não troca.
        modelosDisponiveis = {"tiny",
                              "base",
                              "small",
                              "medium",
                              "large-v3",
                              "diarizacao",
                              "whisper-sherpa-large-v3-encoder",
                              "whisper-sherpa-large-v3-decoder",
                              "whisper-sherpa-large-v3-tokens",
                              "pyannote-segmentation"};
        manager = new QNetworkAccessManager();
    }

    ~Impl() {
        abortarDownload();
        if (threadValidacao) {
            threadValidacao->quit();
            threadValidacao->wait(3000);
            threadValidacao->deleteLater();
        }
        if (manager) {
            manager->deleteLater();
        }
    }

    QString urlParaModelo(const QString& nome) const {
        if (nome == "diarizacao") {
            // ID-288/F5: CAM++ advanced (3D-Speaker, Apache-2.0, dim 192). Hospedado
            // numa release do sherpa-onnx (k2-fsa). ATENÇÃO: a TAG tem o typo
            // "recongition" (assim mesmo no host — não corrigir). github.com redireciona
            // (HTTPS→HTTPS) para release-assets.githubusercontent.com; o
            // NoLessSafeRedirectPolicy mantém a garantia HTTPS-only no salto.
            return "https://github.com/k2-fsa/sherpa-onnx/releases/download/"
                   "speaker-recongition-models/"
                   "3dspeaker_speech_campplus_sv_zh_en_16k-common_advanced.onnx";
        }
        // R1.2 — modelos ONNX do sherpa-onnx (k2-fsa GitHub releases). Todos os 3
        // arquivos do Whisper large-v3 ONNX vivem dentro de UM tarball
        // (sherpa-onnx-whisper-large-v3.tar.bz2). Aqui a URL é a do tarball para os
        // 3 ids — a extração que separa encoder/decoder/tokens e os move para os
        // caminhoFinal() é responsabilidade do downloader/extrator (R1.3/R2); este
        // catálogo apenas conhece o artefato e pina os SHA-256 por-arquivo. URLs
        // do spike §5.2. NoLessSafeRedirectPolicy mantém HTTPS-only no salto.
        if (nome == "whisper-sherpa-large-v3-encoder" ||
            nome == "whisper-sherpa-large-v3-decoder" || nome == "whisper-sherpa-large-v3-tokens") {
            return "https://github.com/k2-fsa/sherpa-onnx/releases/download/"
                   "asr-models/sherpa-onnx-whisper-large-v3.tar.bz2";
        }
        if (nome == "pyannote-segmentation") {
            // pyannote-segmentation-3.0 (ID-308). Tarball expande em model.onnx.
            return "https://github.com/k2-fsa/sherpa-onnx/releases/download/"
                   "speaker-segmentation-models/"
                   "sherpa-onnx-pyannote-segmentation-3-0.tar.bz2";
        }
        // Usa modelo multilinguagem (sem .en) — melhor para PT-BR
        return QString("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-%1.bin")
            .arg(nome);
    }

    // Nome (ou caminho RELATIVO ao diretório de modelos) do arquivo final de um
    // modelo. Fonte única usada por caminhoFinal()/caminhoTemp() — evita divergência
    // de extensão/local entre os dois.
    // R1.2: os ONNX do sherpa têm nome de arquivo próprio (encoder/decoder/seg em
    // .onnx, tokens em .txt); os ggml do whisper.cpp seguem o padrão ggml-<id>.bin.
    // R1.6: os 3 ids do Whisper sherpa NÃO ficam soltos no diretório de modelos —
    // vivem no SUBDIRETÓRIO <kSubdirModelo>/ com os NOMES NATIVOS do tarball, que é
    // exatamente o que o adapter (MotorSherpaWhisper) procura. As constantes vêm do
    // header do adapter (fonte única da verdade do layout — DRY).
    QString nomeArquivoFinal(const QString& nome) const {
        if (nome == "diarizacao") {
            return QStringLiteral("diarizacao.onnx");
        }
        if (nome == "whisper-sherpa-large-v3-encoder") {
            return QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo) + "/" +
                   QString::fromLatin1(MotorSherpaWhisper::kEncoderNome);
        }
        if (nome == "whisper-sherpa-large-v3-decoder") {
            return QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo) + "/" +
                   QString::fromLatin1(MotorSherpaWhisper::kDecoderNome);
        }
        if (nome == "whisper-sherpa-large-v3-tokens") {
            return QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo) + "/" +
                   QString::fromLatin1(MotorSherpaWhisper::kTokensNome);
        }
        if (nome == "pyannote-segmentation") {
            return QStringLiteral("pyannote-segmentation.onnx");
        }
        return "ggml-" + nome + ".bin";
    }

    QString caminhoFinal(const QString& nome) const {
        return diretorioModelos + "/" + nomeArquivoFinal(nome);
    }

    QString caminhoTemp(const QString& nome) const {
        return diretorioModelos + "/" + nomeArquivoFinal(nome) + ".part";
    }

    // ID-212 (CWE-22/CWE-23 path traversal): o nomeDestino vem do chamador e era
    // concatenado cru no caminho de saída. "../" gravaria o .part / arquivo final
    // FORA do diretório de modelos (escrita arbitrária de conteúdo vindo da rede).
    // Faceta do NOME, distinta de ID-179 (que travou scheme/host da URL).
    //
    // Defesa em profundidade (3 camadas, fail-secure):
    //   1. Allowlist: mantém só [A-Za-z0-9._-]; remove o resto (inclui '/', '\\', NUL).
    //   2. Rejeita nome saneado vazio OU que ainda contenha ".." (defesa redundante:
    //      a allowlist já tira '/', mas ".." sem barra também é recusado por garantia).
    //   3. Confina por canonicalização: o arquivo final precisa resolver DENTRO de
    //      diretorioModelos canônico. Cobre symlink/edge-cases que a string não pega.
    //
    // Retorna o nome saneado (seguro p/ compor o path) ou nullopt se inválido.
    std::optional<QString> sanitizarNomeDestino(const QString& nomeBruto) const {
        // Camada 1 — allowlist de caracteres.
        static const QRegularExpression naoPermitido(QStringLiteral("[^A-Za-z0-9._-]"));
        QString limpo = nomeBruto;
        limpo.remove(naoPermitido);

        // Camada 2 — vazio ou com ".." => rejeita.
        if (limpo.isEmpty() || limpo.contains(QStringLiteral(".."))) {
            return std::nullopt;
        }

        // Camada 3 — confinamento por canonicalização de path.
        // diretorioModelos já existe (mkpath no ctor) => canonicalFilePath resolve.
        // O alvo (.part) ainda não existe => canonicalFilePath retornaria vazio;
        // usamos absoluteFilePath + cleanPath e checamos o prefixo contra o
        // diretório canônico, garantindo que o destino fica sob o diretório.
        const QString baseCanon = QFileInfo(diretorioModelos).canonicalFilePath();
        if (baseCanon.isEmpty()) {
            return std::nullopt; // diretório de modelos sumiu => fail-secure.
        }
        const QString alvo =
            QDir::cleanPath(QFileInfo(diretorioModelos + "/" + limpo).absoluteFilePath());

        // Precisa estar EM baseCanon (prefixo + separador), nunca o próprio diretório
        // nem um irmão cujo nome começa igual (ex: ".../models-evil").
        const QString prefixo = baseCanon + "/";
        if (!alvo.startsWith(prefixo) || alvo.size() <= prefixo.size()) {
            return std::nullopt;
        }
        return limpo;
    }

    bool supportsResume(QNetworkReply* reply) const {
        // HTTP 206 Partial Content + header Accept-Ranges indicam suporte a resume
        return reply->hasRawHeader("Accept-Ranges") &&
               reply->rawHeader("Accept-Ranges").toLower() == "bytes";
    }

    void abortarDownload() {
        if (reply) {
            reply->abort();
            reply->deleteLater();
            reply = nullptr;
        }
        if (arquivoTemp.isOpen()) {
            arquivoTemp.close();
        }
        downloadEmProgresso = false;
    }

    // Salva hash calculado localmente (pos-download) para referencia futura
    void salvarHashLocal(const QString& nomeModelo, const QString& caminho) {
        QString hash = ModelChecksum::calcularSHA256(caminho);
        if (hash.isEmpty())
            return;

        QFile f(arquivoHashesLocais);
        QMap<QString, QString> hashes;

        // Le hashes existentes
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&f);
            while (!in.atEnd()) {
                QString linha = in.readLine().trimmed();
                if (linha.isEmpty() || linha.startsWith('#'))
                    continue;
                qsizetype sep = linha.indexOf(' ');
                if (sep > 0) {
                    hashes[linha.left(sep)] = linha.mid(static_cast<int>(sep + 1));
                }
            }
            f.close();
        }

        hashes[nomeModelo] = hash;

        // Reescreve arquivo
        if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            QTextStream out(&f);
            out << "# Hashes calculados localmente — não edite manualmente\n";
            for (auto it = hashes.constBegin(); it != hashes.constEnd(); ++it) {
                out << it.key() << ' ' << it.value() << '\n';
            }
            f.close();
            qDebug() << "ModelChecksum: Hash local salvo para" << nomeModelo << ":" << hash;
        }
    }

    // Retorna hash salvo localmente (daquele que já foi baixado antes)
    QString hashLocal(const QString& nomeModelo) const {
        QFile f(arquivoHashesLocais);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();

        QTextStream in(&f);
        while (!in.atEnd()) {
            QString linha = in.readLine().trimmed();
            if (linha.isEmpty() || linha.startsWith('#'))
                continue;
            qsizetype sep = linha.indexOf(' ');
            if (sep > 0) {
                QString chave = linha.left(static_cast<int>(sep));
                if (chave == nomeModelo) {
                    return linha.mid(sep + 1);
                }
            }
        }
        return QString();
    }
};

// ============================================================
// GerenciadorModelos — interface p�blica
// ============================================================

GerenciadorModelos::GerenciadorModelos(QObject* parent)
    : IDownloadModelos(parent) // ID-155: base QObject agora via a porta
      ,
      pimpl_(std::make_unique<Impl>()) {}

GerenciadorModelos::~GerenciadorModelos() = default;

std::vector<QString> GerenciadorModelos::catalogoModelos() {
    // R1.2: além dos ggml-*.bin (whisper.cpp) e do CAM++ ('diarizacao'), os
    // modelos ONNX do sherpa-onnx — Whisper large-v3 ONNX (3 arquivos do tarball:
    // encoder/decoder/tokens) e pyannote-segmentation-3.0 (ID-308). Mantém esta
    // lista em sincronia com Impl::modelosDisponiveis (mesma fonte da verdade).
    return {"tiny",
            "base",
            "small",
            "medium",
            "large-v3",
            "diarizacao",
            "whisper-sherpa-large-v3-encoder",
            "whisper-sherpa-large-v3-decoder",
            "whisper-sherpa-large-v3-tokens",
            "pyannote-segmentation"};
}

QJsonDocument GerenciadorModelos::carregarCatalogo() {
    // ID-137: carrega o catálogo completo de engines. Tenta fontes em ordem de
    // preferência; a primeira que produzir um JSON com objeto raiz contendo o
    // array "engines" vence. JSON malformado é ignorado (qWarning) e a busca
    // segue. Fail-safe: o resource embarcado (:/data/engines.json) é o último
    // recurso e está sempre presente no binário.

    // R1.3/C4: rebaixa "installed" de engines que dependem de compilação quando o
    // binário NÃO foi compilado com a feature. Fecha o C4: oferecer um engine
    // não-compilado faz a UI deixar selecioná-lo e a transcrição voltar VAZIA em
    // silêncio. A capacidade é compile-time (MotorSherpaWhisper::compiladoComSherpa).
    // Política: só REBAIXA (true→false); nunca promove (um engine marcado false no
    // JSON por outro motivo — ex.: modelo não baixado — permanece false).
    const auto ajustarInstalledPorCompilacao = [](QJsonDocument doc) -> QJsonDocument {
        if (MotorSherpaWhisper::compiladoComSherpa())
            return doc; // compilado com sherpa → respeita o JSON como está.
        QJsonObject raiz = doc.object();
        QJsonArray engines = raiz.value(QStringLiteral("engines")).toArray();
        bool mudou = false;
        for (QJsonValueRef ref : engines) {
            QJsonObject eng = ref.toObject();
            const QString id = eng.value(QStringLiteral("id")).toString();
            // Engines que SÓ existem sob HAS_SHERPA_ONNX.
            if ((id == QStringLiteral("whisper-sherpa") ||
                 id == QStringLiteral("diarizacao-sherpa")) &&
                eng.value(QStringLiteral("installed")).toBool()) {
                eng[QStringLiteral("installed")] = false;
                ref = eng;
                mudou = true;
                qInfo() << "GerenciadorModelos: engine" << id
                        << "rebaixado para installed=false (binário sem HAS_SHERPA_ONNX).";
            }
        }
        if (mudou) {
            raiz[QStringLiteral("engines")] = engines;
            return QJsonDocument(raiz);
        }
        return doc;
    };

    // Lambda: lê um caminho e devolve QJsonDocument válido (com "engines") ou nulo.
    const auto tentar = [](const QString& caminho) -> QJsonDocument {
        QFile f(caminho);
        if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return {};
        }
        const QByteArray bruto = f.readAll();
        f.close();

        QJsonParseError perr{};
        QJsonDocument doc = QJsonDocument::fromJson(bruto, &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
            qWarning() << "GerenciadorModelos::carregarCatalogo: JSON inválido em" << caminho << "—"
                       << perr.errorString();
            return {};
        }
        if (!doc.object().value(QStringLiteral("engines")).isArray()) {
            qWarning() << "GerenciadorModelos::carregarCatalogo: sem array 'engines' em" << caminho;
            return {};
        }
        return doc;
    };

    // Fontes, em ordem de preferência.
    const QStringList fontes = {
        // 1. Override do usuário em AppConfigLocation (sem recompilar).
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/engines.json",
        // 2. config/ relativo ao binário (modo desenvolvimento).
        QCoreApplication::applicationDirPath() + "/config/engines.json",
        // 3. Resource embarcado (sempre presente no binário).
        QStringLiteral(":/data/engines.json"),
    };

    for (const QString& fonte : fontes) {
        QJsonDocument doc = tentar(fonte);
        if (!doc.isNull()) {
            qDebug() << "GerenciadorModelos::carregarCatalogo: catálogo carregado de" << fonte;
            return ajustarInstalledPorCompilacao(std::move(doc));
        }
    }

    qCritical() << "GerenciadorModelos::carregarCatalogo: nenhuma fonte de catálogo"
                   " válida encontrada — retornando documento nulo";
    return {};
}

QStringList GerenciadorModelos::listarModelosDisponiveis() const {
    // ID-184: override da porta IDownloadModelos. Delega ao catálogo estático
    // (fonte única da verdade) e converte para QStringList que a UI consome.
    QStringList lista;
    for (const auto& nome : catalogoModelos()) {
        lista.append(nome);
    }
    return lista;
}

QString GerenciadorModelos::caminhoModelo(const QString& nomeModelo) const {
    return pimpl_->caminhoFinal(nomeModelo);
}

GerenciadorModelos::IntegridadeModelo
GerenciadorModelos::verificarIntegridadePreCarga(const QString& nomeModelo) const {
    const QString caminho = pimpl_->caminhoFinal(nomeModelo);
    if (caminho.isEmpty() || !QFile::exists(caminho)) {
        return IntegridadeModelo::ArquivoAusente;
    }

    // Hash de referência: pin oficial pinado em ModelChecksum primeiro; se não há
    // (ex.: modelo customizado via URL), cai pro pin LOCAL gravado
    // no primeiro download (.hashes) — que ao menos detecta adulteração pós-download.
    QString hashEsperado = ModelChecksum::getHashEsperado(nomeModelo);
    if (hashEsperado.isEmpty()) {
        hashEsperado = pimpl_->hashLocal(nomeModelo);
    }
    if (hashEsperado.isEmpty()) {
        // ID-178 / MUDANÇA 3: sem QUALQUER referência (nem oficial, nem local).
        // Não trava — o usuário pode ter trazido um modelo próprio. Apenas sinaliza.
        return IntegridadeModelo::SemReferencia;
    }

    // Há referência: validar() é fail-secure, mas aqui hashEsperado != "" então o
    // resultado reflete o cotejo real do conteúdo (true = bate, false = divergiu).
    return ModelChecksum::validar(caminho, hashEsperado) ? IntegridadeModelo::Verificada
                                                         : IntegridadeModelo::HashDivergente;
}

bool GerenciadorModelos::modeloPresente(const QString& nomeModelo) const {
    // ID-289: checagem LEVE — só existência e tamanho > 0, SEM recalcular sha256
    // (large-v3 tem 2,9 GB; hashear na thread da UI a cada abertura travaria o
    // wizard). A integridade contra o hash é revalidada quando o motor carrega.
    const QString caminho = pimpl_->caminhoFinal(nomeModelo);
    if (caminho.isEmpty())
        return false;
    const QFileInfo fi(caminho);
    return fi.exists() && fi.size() > 0;
}

bool GerenciadorModelos::modeloDisponivel(const QString& nomeModelo) const {
    // Política da MUDANÇA 3 (ID-178): "disponível" = existe e NÃO está com a
    // integridade comprometida. Verificada e SemReferencia contam como disponível
    // (sem pin oficial → avisar, não travar); apenas hash DIVERGENTE (corrupção/
    // adulteração contra um hash conhecido) ou arquivo ausente desqualificam.
    switch (verificarIntegridadePreCarga(nomeModelo)) {
    case IntegridadeModelo::Verificada:
        return true;
    case IntegridadeModelo::SemReferencia:
        qWarning() << "GerenciadorModelos: Sem hash de referência para" << nomeModelo
                   << "— aceitando arquivo existente (ID-178: avisar, não travar)";
        return true; // sem pin → permite, mas registra o aviso (não silencioso)
    case IntegridadeModelo::HashDivergente:
        qCritical() << "GerenciadorModelos: Hash DIVERGENTE para" << nomeModelo
                    << "— integridade comprometida; modelo indisponível (ID-178)";
        return false;
    case IntegridadeModelo::ArquivoAusente:
        return false;
    }
    return false; // fail-secure: enum inesperado → indisponível
}

std::expected<void, ErroModelo> GerenciadorModelos::baixarModelo(const QString& nomeModelo) {
    using namespace std;

    auto& impl = *pimpl_;

    // Valida nome do modelo
    if (find(impl.modelosDisponiveis.begin(), impl.modelosDisponiveis.end(), nomeModelo) ==
        impl.modelosDisponiveis.end()) {
        qWarning() << "GerenciadorModelos: Modelo inválido" << nomeModelo;
        emit downloadErro(nomeModelo, QString("Modelo desconhecido: %1").arg(nomeModelo));
        return std::unexpected(ErroModelo::ModeloDesconhecido);
    }

    if (impl.downloadEmProgresso) {
        qWarning() << "GerenciadorModelos: Download já em progresso — aguarde";
        emit downloadErro(nomeModelo, "Já existe um download em progresso");
        return std::unexpected(ErroModelo::JaEmAndamento);
    }

    // Se já existe e é válido, notifica e sai
    if (modeloDisponivel(nomeModelo)) {
        qDebug() << "GerenciadorModelos: Modelo já baixado e íntegro:" << nomeModelo;
        emit downloadConcluido(nomeModelo);
        return {};
    }

    // Setup — limpa.resumo anterior se existir
    impl.cancelado = false;
    impl.info = InfoModelo{.nome = nomeModelo,
                           .url = impl.urlParaModelo(nomeModelo),
                           .caminhoTemp = impl.caminhoTemp(nomeModelo),
                           .caminhoFinal = impl.caminhoFinal(nomeModelo),
                           .tamanhoTotal = 0,
                           .jaBaixado = 0,
                           .downloadResumivel = false,
                           .tentativasRestantes = 10,
                           .bandwidthKbps = impl.bandwidthGlobalKbps};

    // Se há arquivo .part, verifica se é download interrompido (resume)
    if (QFile::exists(impl.info.caminhoTemp)) {
        impl.info.jaBaixado = QFileInfo(impl.info.caminhoTemp).size();
        qDebug() << "GerenciadorModelos: Arquivo parcial encontrado (" << impl.info.jaBaixado
                 << "bytes) — tentará resume";
    }

    impl.downloadEmProgresso = true;
    iniciarRequest();
    return {};
}

void GerenciadorModelos::iniciarRequest() {
    auto& impl = *pimpl_;

    QNetworkRequest request(QUrl(impl.info.url));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "voice-medical-transcriber/0.1");

    // Resume: envia Range header se tem bytes parciais
    if (impl.info.jaBaixado > 0) {
        QString range = QString("bytes=%1-").arg(impl.info.jaBaixado);
        request.setRawHeader("Range", range.toUtf8());
        qDebug() << "GerenciadorModelos: Solicitando resume a partir de" << impl.info.jaBaixado
                 << "bytes";
    }

    impl.reply = impl.manager->get(request);

    // Sinais do reply
    connect(impl.reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                auto& info = pimpl_->info;

                // Se veio 206 com Content-Range, calcula o total real
                if (total == 0 && received > 0 && info.jaBaixado > 0) {
                    // O servidor pode não mandar Content-Length em 206
                    // Nesse caso, received = quanto veio nesta resposta
                    // O tamanho total vem do header Content-Range
                }

                // Atualiza progresso considerando offset do resume
                qint64 totalAbs = (total > 0) ? (info.jaBaixado + total) : 0;
                float progresso = (totalAbs > 0) ? static_cast<float>(info.jaBaixado + received) /
                                                       static_cast<float>(totalAbs)
                                                 : 0.0f;
                progresso = std::clamp(progresso, 0.0f, 1.0f);

                emit downloadProgresso(info.nome, progresso);
            });

    connect(impl.reply, &QNetworkReply::finished, this, [this]() { processarFimRequest(); });

    // Error signal (erros de rede, não HTTP)
    connect(impl.reply, &QNetworkReply::errorOccurred, this,
            [this](QNetworkReply::NetworkError erro) {
                qWarning() << "GerenciadorModelos: Erro de rede:" << erro
                           << pimpl_->reply->errorString();
            });
}

void GerenciadorModelos::processarFimRequest() {
    auto& impl = *pimpl_;
    if (impl.cancelado)
        return;

    QNetworkReply* reply = impl.reply;
    if (!reply)
        return;

    QString nome = impl.info.nome;
    bool temErro = reply->error() != QNetworkReply::NoError;
    int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    // Abrir arquivo para escrever (append se resume, truncate se novo)
    if (!impl.arquivoTemp.isOpen()) {
        // R1.6: caminhoFinal/caminhoTemp de alguns modelos (Whisper sherpa) vivem num
        // SUBDIRETÓRIO (<dirModelos>/sherpa-whisper-large-v3/...). O ctor só cria o
        // dirModelos raiz — sem este mkpath, open()/rename() falhariam para o sherpa.
        // QFileInfo(...).absolutePath() é o diretório-pai do .part (= o subdir alvo).
        QDir().mkpath(QFileInfo(impl.info.caminhoTemp).absolutePath());
        impl.arquivoTemp.setFileName(impl.info.caminhoTemp);
        QIODevice::OpenMode mode =
            (impl.info.jaBaixado > 0) ? QIODevice::Append : QIODevice::WriteOnly;
        if (!impl.arquivoTemp.open(mode | QIODevice::Unbuffered)) {
            emit downloadErro(nome, "Não foi possível abrir arquivo temporário");
            impl.downloadEmProgresso = false;
            reply->deleteLater();
            impl.reply = nullptr;
            return;
        }
    }

    if (temErro) {
        // Erro de rede — tenta retry se ainda tiver tentativas
        if (impl.info.tentativasRestantes > 0) {
            impl.info.tentativasRestantes--;
            qWarning() << "GerenciadorModelos: Retry" << (10 - impl.info.tentativasRestantes)
                       << "/10 após erro:" << reply->errorString();
            reply->deleteLater();
            impl.reply = nullptr;
            QTimer::singleShot(2000, this, [this]() { iniciarRequest(); });
            return;
        }
        emit downloadErro(nome, QString("Falha após 10 tentativas: %1").arg(reply->errorString()));
        impl.arquivoTemp.close();
        impl.downloadEmProgresso = false;
        reply->deleteLater();
        impl.reply = nullptr;
        return;
    }

    // Sucesso HTTP
    if (httpStatus == 200 || httpStatus == 206) {
        // 200 = download novo / 206 = resume
        impl.info.downloadResumivel = impl.supportsResume(reply);
        impl.info.tamanhoTotal = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if (httpStatus == 206) {
            // Em resume parcial, Content-Length é o tamanho DESTA resposta
            // O total é jaBaixado + ContentLength
            impl.info.tamanhoTotal += impl.info.jaBaixado;
        }

        QByteArray dados = reply->readAll();
        if (!dados.isEmpty()) {
            impl.arquivoTemp.write(dados);
            impl.arquivoTemp.flush();
            // ID-196: msleep na main thread bloqueava a UI. Throttle por sleep
            // após receber todos os dados não limita a banda de forma eficaz —
            // o dado já foi recebido. Removido: throttle real deve ser feito
            // via QNetworkRequest::ThrottleNetworkRequestsFeature ou leitura
            // parcial em readyRead, não por sleep em finished.
        }

        impl.arquivoTemp.close();
        reply->deleteLater();
        impl.reply = nullptr;

        // Verifica se download está completo
        qint64 tamanhoFinal = QFileInfo(impl.arquivoTemp).size();
        bool completo = (impl.info.tamanhoTotal > 0)
                            ? (tamanhoFinal >= impl.info.tamanhoTotal)
                            : (httpStatus == 200); // Sem Content-Length, 200 = completo

        if (completo) {
            // Finaliza: renomeia .part → .bin
            impl.arquivoTemp.rename(impl.arquivoTemp.fileName(), impl.info.caminhoFinal);
            qDebug() << "GerenciadorModelos: Download completo:" << impl.info.caminhoFinal;

            // Validação em thread separada
            validarEmThread(nome, impl.info.caminhoFinal);
        } else {
            // Falta bytes — tenta resume automaticamente
            impl.info.jaBaixado = tamanhoFinal;
            qDebug() << "GerenciadorModelos: Download incompleto (" << tamanhoFinal << "/"
                     << impl.info.tamanhoTotal << ") — tentando resume";
            QTimer::singleShot(1000, this, [this]() { iniciarRequest(); });
        }
        return;
    }

    if (httpStatus == 416) {
        // Range fora do arquivo — reinicia do zero
        qWarning() << "GerenciadorModelos: Range inválido (416) — reiniciando";
        QFile::remove(impl.info.caminhoTemp);
        impl.info.jaBaixado = 0;
        QTimer::singleShot(1000, this, [this]() { iniciarRequest(); });
        return;
    }

    // Outro código HTTP inesperado
    emit downloadErro(nome, QString("Erro HTTP: %1").arg(httpStatus));
    impl.arquivoTemp.close();
    impl.downloadEmProgresso = false;
    reply->deleteLater();
    impl.reply = nullptr;
}

void GerenciadorModelos::validarEmThread(const QString& nomeModelo, const QString& caminho) {
    auto& impl = *pimpl_;

    // Determina hash esperado
    QString hashEsperado = ModelChecksum::getHashEsperado(nomeModelo);
    if (hashEsperado.isEmpty()) {
        hashEsperado = impl.hashLocal(nomeModelo);
    }

    // Se não tem nenhum hash, só aceita
    if (hashEsperado.isEmpty()) {
        qDebug() << "GerenciadorModelos: Sem hash de referência — aceitando" << caminho;
        impl.downloadEmProgresso = false;
        emit downloadConcluido(nomeModelo);
        return;
    }

    // Lança thread para calcular hash
    // QPointer se zera automaticamente se GerenciadorModelos for destruído durante a validação
    QPointer<GerenciadorModelos> guard(this);
    impl.threadValidacao = QThread::create([guard, nomeModelo, caminho, hashEsperado]() {
        qDebug() << "GerenciadorModelos: Calculando hash em thread separada...";
        // ModelChecksum::validar é estático — seguro sem this
        bool valido = ModelChecksum::validar(caminho, hashEsperado);

        // Só posta no event loop do objeto se ele ainda existir
        if (guard) {
            QMetaObject::invokeMethod(
                guard.data(),
                [guard, nomeModelo, caminho, valido]() {
                    // Segunda verificação dentro do slot — a destruição pode ter ocorrido
                    // enquanto o invokeMethod estava enfileirado
                    if (!guard)
                        return;
                    auto& impl = *guard->pimpl_;
                    impl.downloadEmProgresso = false;

                    if (valido) {
                        // Salva hash calculado para futuras referências
                        impl.salvarHashLocal(nomeModelo, caminho);
                        emit guard->downloadConcluido(nomeModelo);
                    } else {
                        // Hash inválido — remove arquivo e notifica erro
                        qCritical()
                            << "GerenciadorModelos: Hash inválido — removendo arquivo corrompido";
                        QFile::remove(caminho);
                        emit guard->downloadErro(nomeModelo,
                                                 "Hash SHA-256 inválido — arquivo corrompido. "
                                                 "Tentará baixar novamente.");
                    }
                },
                Qt::QueuedConnection);
        }
    });

    // ID-159: sem deleteLater, QThread* fica sem dono se validarDownload() chamado 2x
    connect(impl.threadValidacao, &QThread::finished, impl.threadValidacao, &QObject::deleteLater);

    emit validacaoIniciada(nomeModelo);
    impl.threadValidacao->start();
}

bool GerenciadorModelos::removerModelo(const QString& nomeModelo) {
    QString caminho = pimpl_->caminhoFinal(nomeModelo);
    QString caminhoTemp = pimpl_->caminhoTemp(nomeModelo);

    bool ok = true;
    if (QFile::exists(caminho) && !QFile::remove(caminho))
        ok = false;
    if (QFile::exists(caminhoTemp) && !QFile::remove(caminhoTemp))
        ok = false;

    return ok;
}

std::expected<void, ErroModelo>
GerenciadorModelos::baixarModeloDeUrl(const QString& nomeDestino, const QString& urlCustomizada) {
    auto& impl = *pimpl_;

    // Valida URL
    if (urlCustomizada.trimmed().isEmpty()) {
        qWarning() << "GerenciadorModelos::baixarModeloDeUrl: URL vazia";
        emit downloadErro(nomeDestino, "URL não pode estar vazia");
        return std::unexpected(ErroModelo::UrlInvalida);
    }

    // ID-179 (CWE-319 cleartext / supply-chain): o modelo baixado vira binário
    // executável (whisper .bin / onnxruntime .onnx). Exigir HTTPS com host
    // válido impede MITM/downgrade e protocolos arbitrários (ftp://, file://,
    // http://). Fail-secure: rejeita ANTES de qualquer I/O de rede.
    QUrl url(urlCustomizada.trimmed());
    if (url.scheme().toLower() != "https" || url.host().isEmpty()) {
        qWarning() << "GerenciadorModelos::baixarModeloDeUrl: URL inválida (apenas HTTPS):"
                   << url.scheme();
        emit downloadErro(nomeDestino, "URL inválida: apenas HTTPS com host válido é permitido");
        return std::unexpected(ErroModelo::UrlInvalida);
    }

    // ID-212 (CWE-22/CWE-23 path traversal no NOME de destino): sanitiza/confina o
    // nome ANTES de compor qualquer path ou tocar o disco (fail-secure). "../" e
    // demais caracteres de path são removidos; o destino é confinado ao diretório

    const std::optional<QString> nomeSeguroOpt = impl.sanitizarNomeDestino(nomeDestino);
    if (!nomeSeguroOpt) {
        qWarning() << "GerenciadorModelos::baixarModeloDeUrl: nome de destino inválido"
                      " (path traversal bloqueado):"
                   << nomeDestino;
        emit downloadErro(nomeDestino,
                          "Nome de destino inválido: use apenas letras, números, '.', '_' e '-'");
        return std::unexpected(ErroModelo::NomeDestinoInvalido);
    }
    const QString nomeSeguro = *nomeSeguroOpt;

    if (impl.downloadEmProgresso) {
        qWarning() << "GerenciadorModelos::baixarModeloDeUrl: Download já em progresso";
        emit downloadErro(nomeDestino, "Já existe um download em progresso");
        return std::unexpected(ErroModelo::JaEmAndamento);
    }

    // Setup — não valida contra modelosDisponiveis (URL customizada).
    // Usa nomeSeguro (saneado) para compor os caminhos; .nome guarda o saneado
    // para que os sinais de progresso/conclusão e o arquivo no disco fiquem
    // consistentes com o que foi efetivamente gravado.
    impl.cancelado = false;
    impl.info = InfoModelo{.nome = nomeSeguro,
                           .url = urlCustomizada.trimmed(),
                           .caminhoTemp = impl.diretorioModelos + "/" + nomeSeguro + ".part",
                           .caminhoFinal = impl.diretorioModelos + "/" + nomeSeguro,
                           .tamanhoTotal = 0,
                           .jaBaixado = 0,
                           .downloadResumivel = false,
                           .tentativasRestantes = 10,
                           .bandwidthKbps = impl.bandwidthGlobalKbps};

    // Se há arquivo .part, verifica se é download interrompido (resume)
    if (QFile::exists(impl.info.caminhoTemp)) {
        impl.info.jaBaixado = QFileInfo(impl.info.caminhoTemp).size();
        qDebug() << "GerenciadorModelos::baixarModeloDeUrl: Arquivo parcial encontrado ("
                 << impl.info.jaBaixado << "bytes) — tentará resume";
    }

    impl.downloadEmProgresso = true;
    iniciarRequest();
    return {};
}

void GerenciadorModelos::cancelarDownload() {
    pimpl_->cancelado = true;
    pimpl_->abortarDownload();
    qDebug() << "GerenciadorModelos: Download cancelado";
}

void GerenciadorModelos::setBandwidthLimit(int kbps) {
    pimpl_->bandwidthGlobalKbps = std::max(0, kbps);
    qDebug() << "GerenciadorModelos: Limite de bandwidth definido para" << kbps << "KB/s";
}

int GerenciadorModelos::getBandwidthLimit() const {
    return pimpl_->bandwidthGlobalKbps;
}

const QString& GerenciadorModelos::getDiretorioModelos() const {
    return pimpl_->diretorioModelos;
}

std::vector<QString> GerenciadorModelos::listarModelosBaixados() const {
    std::vector<QString> baixados;
    QDir dir(pimpl_->diretorioModelos);
    for (const QString& modelo : pimpl_->modelosDisponiveis) {
        if (QFile::exists(pimpl_->caminhoFinal(modelo))) {
            baixados.push_back(modelo);
        }
    }
    return baixados;
}
