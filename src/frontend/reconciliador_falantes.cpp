#include "frontend/reconciliador_falantes.hpp"

QString ReconciliadorFalantes::resolver(const QString& id,
                                        const QMap<QString, QString>& redirects) {
    QString atual = id;
    // Guarda anti-ciclo: o nº de saltos nunca excede o nº de arestas.
    int saltos = redirects.size() + 1;
    while (saltos-- > 0) {
        auto it = redirects.constFind(atual);
        if (it == redirects.constEnd())
            return atual;
        atual = it.value();
    }
    return atual;
}

QVector<SegmentoTranscricao> ReconciliadorFalantes::aplicar(
    const QVector<SegmentoTranscricao>& segmentos,
    const QMap<QString, QString>&        redirects) {

    if (redirects.isEmpty())
        return segmentos;

    QVector<SegmentoTranscricao> out;
    out.reserve(segmentos.size());
    for (const auto& seg : segmentos) {
        SegmentoTranscricao copia = seg;
        copia.falante_id = resolver(seg.falante_id, redirects);
        out.append(copia);
    }
    return out;
}

void ReconciliadorFalantes::fundir(QMap<QString, QString>& redirects,
                                   const QString& origem, const QString& destino) {
    // Destino efetivo: se o destino já foi absorvido por outro, segue a cadeia.
    const QString destinoEfetivo = resolver(destino, redirects);
    if (origem == destinoEfetivo)
        return;  // no-op: já apontam para o mesmo lugar (ou origem==destino)

    // Reaponta quem já apontava para `origem` (mantém o grafo plano = reversível
    // por aresta única). Ex.: se C→A existia e funde A→B, C passa a C→B.
    for (auto it = redirects.begin(); it != redirects.end(); ++it) {
        if (it.value() == origem)
            it.value() = destinoEfetivo;
    }
    redirects.insert(origem, destinoEfetivo);
}

bool ReconciliadorFalantes::desfazer(QMap<QString, QString>& redirects,
                                     const QString& origem) {
    return redirects.remove(origem) > 0;
}
