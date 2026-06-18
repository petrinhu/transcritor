#include "backend/leitor_escritor_arquivos.hpp"
#include "foundation/audio_constants.hpp"
#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QTextStream>
#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

// Estrutura para o cabeçalho WAV
struct WavHeader {
    char riff[4] = {'R', 'I', 'F', 'F'};
    uint32_t fileSize = 0;
    char wave[4] = {'W', 'A', 'V', 'E'};
    char fmt[4] = {'f', 'm', 't', ' '};
    uint32_t fmtSize = 16;
    uint16_t audioFormat = 1; // PCM
    uint16_t numChannels = 0;
    uint32_t sampleRate = 0;
    uint32_t byteRate = 0;
    uint16_t blockAlign = 0;
    uint16_t bitsPerSample = 0;
    char data[4] = {'d', 'a', 't', 'a'};
    uint32_t dataSize = 0;
};

std::vector<float> LeitorEscritorArquivos::carregarAudio(const QString& caminho) const {
    std::vector<float> pcm;
    AVFormatContext* fmt_ctx = nullptr;

    if (avformat_open_input(&fmt_ctx, caminho.toUtf8().constData(), nullptr, nullptr) < 0) {
        qWarning() << "FFmpeg: Falha ao abrir arquivo" << caminho;
        return {};
    }

    if (avformat_find_stream_info(fmt_ctx, nullptr) < 0) {
        avformat_close_input(&fmt_ctx);
        return {};
    }

    int audio_stream_idx = -1;
    for (unsigned int i = 0; i < fmt_ctx->nb_streams; i++) {
        if (fmt_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            audio_stream_idx = static_cast<int>(i);
            break;
        }
    }

    if (audio_stream_idx == -1) {
        avformat_close_input(&fmt_ctx);
        return {};
    }

    AVCodecParameters* codecpar = fmt_ctx->streams[audio_stream_idx]->codecpar;
    // ID-188: codec desconhecido → nullptr; passar ao alloc/parameters/open = UB/crash
    const AVCodec* codec = avcodec_find_decoder(codecpar->codec_id);
    if (!codec) {
        qWarning() << "LeitorEscritorArquivos: codec não suportado (id" << codecpar->codec_id
                   << ")";
        avformat_close_input(&fmt_ctx);
        return {};
    }
    AVCodecContext* codec_ctx = avcodec_alloc_context3(codec);
    if (!codec_ctx) {
        avformat_close_input(&fmt_ctx);
        return {};
    }
    avcodec_parameters_to_context(codec_ctx, codecpar);

    if (avcodec_open2(codec_ctx, codec, nullptr) < 0) {
        avcodec_free_context(&codec_ctx);
        avformat_close_input(&fmt_ctx);
        return {};
    }

    SwrContext* swr_ctx = swr_alloc();
    av_opt_set_chlayout(swr_ctx, "in_chlayout", &codec_ctx->ch_layout, 0);
    av_opt_set_int(swr_ctx, "in_sample_rate", codec_ctx->sample_rate, 0);
    av_opt_set_sample_fmt(swr_ctx, "in_sample_fmt", codec_ctx->sample_fmt, 0);

    AVChannelLayout out_ch_layout;
    av_channel_layout_default(&out_ch_layout, 1);
    av_opt_set_chlayout(swr_ctx, "out_chlayout", &out_ch_layout, 0);
    av_opt_set_int(swr_ctx, "out_sample_rate", audio::kSampleRate, 0);
    av_opt_set_sample_fmt(swr_ctx, "out_sample_fmt", AV_SAMPLE_FMT_FLT, 0);
    // ID-191: swr_init pode falhar; contextos não liberados em falha → leak.
    // ID-279: branch de falha inalcançável por teste funcional (in/out derivam de
    // decoder válido + alvo fixo 16kHz/mono/FLT). Happy path adjacente coberto por
    // tdd_carregarAudioWAVSintetico; o não-leak deste branch é coberto por A05 (LSan).
    if (swr_init(swr_ctx) < 0) {
        qWarning() << "LeitorEscritorArquivos: swr_init falhou";
        swr_free(&swr_ctx);
        avcodec_free_context(&codec_ctx);
        avformat_close_input(&fmt_ctx);
        return {};
    }

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();

    while (av_read_frame(fmt_ctx, pkt) >= 0) {
        if (pkt->stream_index == audio_stream_idx) {
            if (avcodec_send_packet(codec_ctx, pkt) >= 0) {
                while (avcodec_receive_frame(codec_ctx, frame) >= 0) {
                    uint8_t* out_data[1];
                    int out_samples = static_cast<int>(av_rescale_rnd(
                        swr_get_delay(swr_ctx, codec_ctx->sample_rate) + frame->nb_samples,
                        audio::kSampleRate, codec_ctx->sample_rate, AV_ROUND_UP));

                    std::vector<float> temp_buf(out_samples);
                    out_data[0] = reinterpret_cast<uint8_t*>(temp_buf.data());

                    int converted = swr_convert(swr_ctx, out_data, out_samples,
                                                (const uint8_t**) frame->data, frame->nb_samples);
                    if (converted > 0) {
                        pcm.insert(pcm.end(), temp_buf.begin(), temp_buf.begin() + converted);
                    }
                }
            }
        }
        av_packet_unref(pkt);
    }

    av_frame_free(&frame);
    av_packet_free(&pkt);
    swr_free(&swr_ctx);
    avcodec_free_context(&codec_ctx);
    avformat_close_input(&fmt_ctx);

    return pcm;
}

bool LeitorEscritorArquivos::salvarAudio(const QString& caminho, const std::vector<float>& dados,
                                         int taxaAmostragem) const {
    QFile file(caminho);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "LeitorEscritorArquivos: Falha ao abrir para escrita:" << caminho;
        return false;
    }

    uint32_t dataSize = static_cast<uint32_t>(dados.size() * sizeof(int16_t));

    WavHeader header;
    header.numChannels = 1;
    header.sampleRate = taxaAmostragem;
    header.bitsPerSample = 16;
    header.blockAlign = header.numChannels * (header.bitsPerSample / 8);
    header.byteRate = header.sampleRate * header.blockAlign;
    header.dataSize = dataSize;
    header.fileSize = sizeof(WavHeader) - 8 + dataSize;

    file.write(reinterpret_cast<const char*>(&header), sizeof(WavHeader));

    // Converte float para int16 e escreve
    for (float sample : dados) {
        // Clamp and convert
        int16_t s = static_cast<int16_t>(std::max(-1.0f, std::min(1.0f, sample)) * 32767.0f);
        file.write(reinterpret_cast<const char*>(&s), sizeof(int16_t));
    }

    file.close();
    qDebug() << "LeitorEscritorArquivos: Áudio salvo em" << caminho << "(" << dados.size()
             << "amostras)";
    return true;
}

bool LeitorEscritorArquivos::salvarMarkdown(const QString& caminho, const QString& conteudo) const {
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "LeitorEscritorArquivos: Falha ao abrir" << caminho;
        return false;
    }
    QTextStream out(&arquivo);
    out << conteudo;
    return true;
}

bool LeitorEscritorArquivos::salvarJson(const QString& caminho, const QString& conteudo) const {
    return salvarMarkdown(caminho, conteudo);
}

QString LeitorEscritorArquivos::carregarArquivo(const QString& caminho) const {
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "LeitorEscritorArquivos: Falha ao abrir" << caminho;
        return {};
    }
    return QTextStream(&arquivo).readAll();
}

// ── ID-06: áudio criptografado — nunca plaintext em disco ────────────────────

bool LeitorEscritorArquivos::salvarAudioCriptografado(const QString& caminho,
                                                      const std::vector<float>& dados,
                                                      int taxaAmostragem,
                                                      ICriptografia& cripto) const {
    // 1. Serializar PCM como WAV em memória (nunca toca disco como plaintext)
    QByteArray wavBytes;
    {
        QDataStream stream(&wavBytes, QIODevice::WriteOnly);
        stream.setByteOrder(QDataStream::LittleEndian);

        uint32_t dataSize = static_cast<uint32_t>(dados.size() * sizeof(int16_t));
        uint16_t channels = 1;
        uint32_t rate = static_cast<uint32_t>(taxaAmostragem);
        uint16_t bps = 16;
        uint16_t blockAlign = channels * static_cast<uint16_t>(bps / 8);
        uint32_t byteRate = rate * blockAlign;

        stream.writeRawData("RIFF", 4);
        stream << uint32_t(36 + dataSize);
        stream.writeRawData("WAVE", 4);
        stream.writeRawData("fmt ", 4);
        stream << uint32_t(16) << uint16_t(1) // PCM
               << channels << rate << byteRate << blockAlign << bps;
        stream.writeRawData("data", 4);
        stream << dataSize;

        for (float sample : dados) {
            auto s = static_cast<int16_t>(std::max(-1.0f, std::min(1.0f, sample)) * 32767.0f);
            stream << s;
        }
    }

    // 2. Base64-encode → bridge binário-safe para criptografarTexto
    //    Cada chamada a criptografarTexto gera um IV aleatório de 96 bits (RAND_bytes)
    //    → seed único por arquivo mesmo com a mesma chave de sessão
    QString base64Wav = QString::fromLatin1(wavBytes.toBase64());
    auto encryptedR = cripto.criptografarTexto(base64Wav);
    // ID-237/118: cifra falhou → gravar arquivo de 0 bytes e retornar true seria perda
    // silenciosa do áudio (dado de saúde) disfarçada de sucesso.
    if (!encryptedR) {
        qWarning() << "LeitorEscritorArquivos: cifra de áudio falhou — não gravado:" << caminho;
        return false;
    }
    const QByteArray& encrypted = *encryptedR;

    // 3. Gravar somente os bytes cifrados no destino
    QFile f(caminho);
    if (!f.open(QFile::WriteOnly)) {
        qWarning() << "LeitorEscritorArquivos: falha ao abrir para escrita:" << caminho;
        return false;
    }
    f.write(encrypted);
    return true;
}

std::vector<float> LeitorEscritorArquivos::carregarAudioCriptografado(const QString& caminho,
                                                                      ICriptografia& cripto) const {
    QFile f(caminho);
    if (!f.open(QFile::ReadOnly))
        return {};
    QByteArray encrypted = f.readAll();
    f.close();

    // Descriptografar → base64 string. ID-118: falha de autenticação/formato → vazio.
    // ID-231: descriptografarTexto devolve SecureString (base64 do WAV, ASCII). Ele se
    // auto-zera ao fim do escopo; convertemos para QByteArray na borda para o base64 decode.
    auto base64WavR = cripto.descriptografarTexto(encrypted);
    if (!base64WavR)
        return {};

    // Decodificar base64 → bytes WAV
    QByteArray base64Bytes(base64WavR->data(), static_cast<int>(base64WavR->size()));
    QByteArray wavBytes = QByteArray::fromBase64(base64Bytes);
    if (wavBytes.size() < 44)
        return {}; // mínimo: 44 bytes de cabeçalho WAV

    // Parsear cabeçalho WAV
    QDataStream stream(wavBytes);
    stream.setByteOrder(QDataStream::LittleEndian);

    char riff[4], wave[4], fmt_[4], data_[4];
    uint32_t fileSize, fmtSize, sampleRate, byteRate, dataSize;
    uint16_t audioFormat, numChannels, blockAlign, bitsPerSample;

    stream.readRawData(riff, 4);
    stream >> fileSize;
    stream.readRawData(wave, 4);
    stream.readRawData(fmt_, 4);
    stream >> fmtSize >> audioFormat >> numChannels >> sampleRate >> byteRate >> blockAlign >>
        bitsPerSample;
    stream.readRawData(data_, 4);
    stream >> dataSize;

    if (QByteArray(riff, 4) != "RIFF" || QByteArray(wave, 4) != "WAVE")
        return {};
    if (audioFormat != 1 || bitsPerSample != 16)
        return {};

    // Ler amostras PCM int16 → float normalizado
    size_t numSamples = dataSize / sizeof(int16_t);
    std::vector<float> resultado;
    resultado.reserve(numSamples);
    for (size_t i = 0; i < numSamples && !stream.atEnd(); ++i) {
        int16_t s;
        stream >> s;
        resultado.push_back(static_cast<float>(s) / 32767.0f);
    }
    return resultado;
}
