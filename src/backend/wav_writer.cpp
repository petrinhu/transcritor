#include "backend/wav_writer.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QUuid>
#include <algorithm>

namespace {

/**
 * @brief Corpo da escrita WAV (header + amostras) num QFile já aberto.
 *
 * Template sobre o container de amostras para servir tanto `std::vector<float>`
 * (caminho plaintext/debug) quanto `SecureVec<float>` (caminho LGPD) SEM cópia
 * intermediária para memória não-zerável — ver nota de segurança em
 * `escreverWavTemporario` (wav_writer.hpp).
 */
template <typename Container>
bool escreverCorpoWav(QFile& file, const Container& amostras, int taxaAmostragem) {
    const auto dataSize = static_cast<uint32_t>(amostras.size() * sizeof(int16_t));

    WavHeader header;
    header.numChannels = 1;
    header.sampleRate = static_cast<uint32_t>(taxaAmostragem);
    header.bitsPerSample = 16;
    header.blockAlign = header.numChannels * (header.bitsPerSample / 8);
    header.byteRate = header.sampleRate * header.blockAlign;
    header.dataSize = dataSize;
    header.fileSize = sizeof(WavHeader) - 8 + dataSize;

    file.write(reinterpret_cast<const char*>(&header), sizeof(WavHeader));

    for (float amostra : amostras) {
        const auto s = static_cast<int16_t>(std::max(-1.0f, std::min(1.0f, amostra)) * 32767.0f);
        file.write(reinterpret_cast<const char*>(&s), sizeof(int16_t));
    }

    // Checa o estado cumulativo em vez de cada write() individualmente — evita
    // overhead por amostra, mas ainda propaga falha de disco/quota (erro com
    // contexto, não engolido).
    return file.error() == QFile::NoError;
}

} // namespace

bool escreverWavInt16(const QString& caminho, const std::vector<float>& amostras,
                      int taxaAmostragem) {
    QFile file(caminho);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "wav_writer: falha ao abrir para escrita:" << caminho;
        return false;
    }

    const bool ok = escreverCorpoWav(file, amostras, taxaAmostragem);
    file.close();
    if (!ok) {
        qWarning() << "wav_writer: falha ao gravar payload WAV:" << caminho;
    }
    return ok;
}

std::expected<QString, ErroSidecar> escreverWavTemporario(const SecureVec<float>& amostras,
                                                          int taxaAmostragem) {
    // 1. Diretório base: XDG_RUNTIME_DIR é preferível (tmpfs por-usuário, limpo
    //    no logout, já 0700 por convenção do systemd-logind); QDir::tempPath()
    //    é o fallback quando a var não existe (ex.: ambiente sem logind).
    QString base = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (base.isEmpty()) {
        qWarning() << "wav_writer: XDG_RUNTIME_DIR ausente — usando QDir::tempPath() como "
                      "fallback (isolamento por-usuário não garantido pelo SO)";
        base = QDir::tempPath();
    }

    const QString dirPath = base + QStringLiteral("/transcritor");
    QDir dir;
    if (!dir.mkpath(dirPath)) {
        qWarning() << "wav_writer: falha ao criar diretório temporário:" << dirPath;
        return std::unexpected(ErroSidecar::WavInvalido);
    }
    // 0700: só o dono lista/atravessa — PII de voz não pode ficar acessível a
    // outros usuários da máquina mesmo em tmpfs compartilhado.
    QFile::setPermissions(dirPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    const QString nomeArquivo =
        QStringLiteral("wav_temp_%1.wav").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const QString caminho = dirPath + QLatin1Char('/') + nomeArquivo;

    QFile file(caminho);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "wav_writer: falha ao abrir WAV temporário para escrita:" << caminho;
        return std::unexpected(ErroSidecar::WavInvalido);
    }
    // Permissão 0600 setada ANTES do payload (dado médico) — sem essa ordem,
    // haveria uma janela em que o arquivo existe com as permissões herdadas do
    // umask do processo (potencialmente mais abertas que 0600).
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    const bool ok = escreverCorpoWav(file, amostras, taxaAmostragem);
    file.close();
    if (!ok) {
        qWarning() << "wav_writer: falha ao gravar payload do WAV temporário:" << caminho;
        return std::unexpected(ErroSidecar::WavInvalido);
    }

    return caminho;
}

bool zerarConteudoArquivo(const QString& caminho) {
    QFile file(caminho);
    if (!file.exists())
        return true; // idempotente — nada a zerar

    const qint64 tamanho = file.size();

    // ReadWrite (NUNCA WriteOnly): WriteOnly implica truncar o arquivo, o que
    // libera os blocos físicos antigos em vez de zerá-los in-place — o
    // conteúdo (PCM de voz) permaneceria recuperável até realocação. Abrir
    // ReadWrite preserva o conteúdo existente para sobrescrita física.
    if (!file.open(QIODevice::ReadWrite)) {
        qWarning() << "wav_writer: falha ao abrir para zeroing:" << caminho;
        return false;
    }

    constexpr qint64 kLote = 1 << 16; // 64 KiB por vez — evita alocar N MB de zeros de uma vez
    const QByteArray zeros(static_cast<int>(std::min<qint64>(tamanho, kLote)), '\0');
    file.seek(0);
    qint64 restante = tamanho;
    while (restante > 0) {
        const qint64 aEscrever = std::min<qint64>(restante, zeros.size());
        file.write(zeros.constData(), aEscrever);
        restante -= aEscrever;
    }
    file.flush();
    const bool ok = file.error() == QFile::NoError;
    file.close();
    return ok;
}

void apagarWavComZeroing(const QString& caminho) {
    if (!QFile::exists(caminho))
        return; // idempotente — nada a apagar

    if (!zerarConteudoArquivo(caminho)) {
        // Best-effort: mesmo se o zeroing falhar, tenta remover — deixar o
        // arquivo órfão (com PII) seria pior que removê-lo sem zerar.
        qWarning() << "wav_writer: zeroing falhou, removendo mesmo assim:" << caminho;
    }

    if (!QFile::remove(caminho)) {
        qWarning() << "wav_writer: falha ao remover WAV temporário (apos zeroing):" << caminho;
    }
}
