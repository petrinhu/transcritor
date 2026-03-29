#include "backend/leitor_escritor_arquivos.hpp"
#include <QFile>
#include <QTextStream>
#include <QDebug>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/opt.h>
}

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

    // Encontrar stream de áudio
    int audio_stream_idx = -1;
    for (unsigned int i = 0; i < fmt_ctx->nb_streams; i++) {
        if (fmt_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            audio_stream_idx = i;
            break;
        }
    }

    if (audio_stream_idx == -1) {
        avformat_close_input(&fmt_ctx);
        return {};
    }

    AVCodecParameters* codecpar = fmt_ctx->streams[audio_stream_idx]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(codecpar->codec_id);
    AVCodecContext* codec_ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(codec_ctx, codecpar);
    
    if (avcodec_open2(codec_ctx, codec, nullptr) < 0) {
        avcodec_free_context(&codec_ctx);
        avformat_close_input(&fmt_ctx);
        return {};
    }

    // Configurar Resampler para 16kHz, Mono, Float32 (Requisito Whisper)
    SwrContext* swr_ctx = swr_alloc();
    av_opt_set_chlayout(swr_ctx, "in_chlayout", &codec_ctx->ch_layout, 0);
    av_opt_set_int(swr_ctx, "in_sample_rate", codec_ctx->sample_rate, 0);
    av_opt_set_sample_fmt(swr_ctx, "in_sample_fmt", codec_ctx->sample_fmt, 0);

    AVChannelLayout out_ch_layout;
    av_channel_layout_default(&out_ch_layout, 1); // Mono
    av_opt_set_chlayout(swr_ctx, "out_chlayout", &out_ch_layout, 0);
    av_opt_set_int(swr_ctx, "out_sample_rate", 16000, 0);
    av_opt_set_sample_fmt(swr_ctx, "out_sample_fmt", AV_SAMPLE_FMT_FLT, 0);
    swr_init(swr_ctx);

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();

    while (av_read_frame(fmt_ctx, pkt) >= 0) {
        if (pkt->stream_index == audio_stream_idx) {
            if (avcodec_send_packet(codec_ctx, pkt) >= 0) {
                while (avcodec_receive_frame(codec_ctx, frame) >= 0) {
                    uint8_t* out_data[1];
                    int out_samples = av_rescale_rnd(swr_get_delay(swr_ctx, codec_ctx->sample_rate) + frame->nb_samples, 16000, codec_ctx->sample_rate, AV_ROUND_UP);
                    
                    std::vector<float> temp_buf(out_samples);
                    out_data[0] = reinterpret_cast<uint8_t*>(temp_buf.data());
                    
                    int converted = swr_convert(swr_ctx, out_data, out_samples, (const uint8_t**)frame->data, frame->nb_samples);
                    if (converted > 0) {
                        pcm.insert(pcm.end(), temp_buf.begin(), temp_buf.begin() + converted);
                    }
                }
            }
        }
        av_packet_unref(pkt);
    }

    // Cleanup
    av_frame_free(&frame);
    av_packet_free(&pkt);
    swr_free(&swr_ctx);
    avcodec_free_context(&codec_ctx);
    avformat_close_input(&fmt_ctx);

    qDebug() << "FFmpeg: Áudio carregado e convertido." << pcm.size() << "amostras.";
    return pcm;
}

bool LeitorEscritorArquivos::salvarAudio(const QString& caminho, const std::vector<float>& dados, int taxaAmostragem) const {
    qDebug() << "LeitorEscritorArquivos: Salvando" << caminho;
    // TODO: Implementar WAV header + dados
    return false;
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
