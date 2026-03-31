#include "middleware/sanitizador_medico.hpp"
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

SanitizadorMedico::SanitizadorMedico() {
    carregarRegrasPadrao();
    carregarSiglasJson();
}

void SanitizadorMedico::carregarRegrasPadrao() {
    // Siglas médicas críticas como fallback
    m_dicionarioSiglas[" pa "] = " Pressão Arterial ";
    m_dicionarioSiglas[" fc "] = " Frequência Cardíaca ";
    m_dicionarioSiglas[" fr "] = " Frequência Respiratória ";
    m_dicionarioSiglas[" sato2 "] = " Saturação de Oxigênio ";
}

#include "middleware/gerenciador_dicionario.hpp"

void SanitizadorMedico::carregarSiglasJson() {
    GerenciadorDicionario dict;
    QString caminho = dict.getCaminhoSiglas();
    
    QFile file(caminho);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "SanitizadorMedico: Falha ao abrir arquivo local de siglas. Tentando recurso...";
        file.setFileName(":/data/siglas.json");
        if (!file.open(QIODevice::ReadOnly)) return;
    }

    QByteArray data = file.readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) {
        qWarning() << "SanitizadorMedico: JSON de siglas em formato inválido";
        return;
    }

    QJsonArray array = doc.array();
    int carregadas = 0;
    for (const QJsonValue& val : array) {
        QJsonObject obj = val.toObject();
        QString chave = obj["chave"].toString();
        QString significado = obj["significado"].toString();
        
        if (!chave.isEmpty() && !significado.isEmpty()) {
            // Adicionamos espaços para garantir substituição correta via regex \b
            m_dicionarioSiglas[" " + chave.toLower() + " "] = " " + significado + " ";
            carregadas++;
        }
    }
    qDebug() << "SanitizadorMedico:" << carregadas << "siglas carregadas do JSON.";
}

QString SanitizadorMedico::processar(const QString& texto) {
    if (texto.isEmpty()) return texto;

    QString resultado = texto;

    // 1. Normalização de caixa (o Whisper às vezes varia)
    // Mantemos o case original mas aplicamos as siglas de forma inteligente

    // 2. Expansão de siglas baseada em regex para evitar substituir partes de palavras
    for (auto it = m_dicionarioSiglas.cbegin(); it != m_dicionarioSiglas.cend(); ++it) {
        QRegularExpression re("\\b" + it.key().trimmed() + "\\b", QRegularExpression::CaseInsensitiveOption);
        resultado.replace(re, it.value().trimmed());
    }

    // 3. Correção de pontuação básica para relatórios
    resultado = corrigirPontuacao(resultado);

    return resultado;
}

QString SanitizadorMedico::corrigirPontuacao(QString texto) {
    // Garante espaço após pontos e vírgulas (comum em transcrição rápida)
    texto.replace(QRegularExpression(",([^\\s])"), ", \\1");
    texto.replace(QRegularExpression("\\.([^\\s])"), ". \\1");

    // Remove espaços duplos
    texto.replace(QRegularExpression("\\s+"), " ");

    // Capitaliza a primeira letra de cada frase
    QRegularExpression re("(^|[\\.\\!\\?])\\s*([a-z])");
    auto matchIterator = re.globalMatch(texto);
    while (matchIterator.hasNext()) {
        auto match = matchIterator.next();
        QString cap = match.captured(2).toUpper();
        texto.replace(match.capturedStart(2), 1, cap);
    }

    return texto.trimmed();
}
