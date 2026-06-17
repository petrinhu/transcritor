#include "middleware/sanitizador_medico.hpp"
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

SanitizadorMedico::SanitizadorMedico() {
    carregarRegrasPadrao();
    carregarSiglasJson();
}

void SanitizadorMedico::carregarRegrasPadrao() {
    // Siglas médicas críticas como fallback. carregarRegrasPadrao() roda ANTES
    // de carregarSiglasJson(); onde a chave existir no JSON do resources/, o
    // valor do JSON prevalece (mesma chave sobrescreve no QMap). Estas entradas
    // garantem cobertura mínima mesmo se o JSON faltar/corromper.
    m_dicionarioSiglas[" pa "] = " Pressão Arterial ";
    m_dicionarioSiglas[" fc "] = " Frequência Cardíaca ";
    m_dicionarioSiglas[" fr "] = " Frequência Respiratória ";
    m_dicionarioSiglas[" sato2 "] = " Saturação de Oxigênio ";

    // Siglas de estrutura de anamnese/evolução PT-BR (W6 / ID-36). As 6 abaixo
    // (HP, HS, AP, EF, HD, PC) NÃO existem em siglas.json — entram de fato aqui.
    // As demais (HDA, QP, HF, EV) já estão no JSON e seu valor canônico
    // prevalece; mantidas como fallback documentado.
    m_dicionarioSiglas[" hda "] = " História da Doença Atual ";
    m_dicionarioSiglas[" qp "] = " Queixa Principal ";
    m_dicionarioSiglas[" hp "] = " História Patológica ";
    m_dicionarioSiglas[" hf "] = " História Familiar ";
    m_dicionarioSiglas[" hs "] = " História Social ";
    m_dicionarioSiglas[" ap "] = " Antecedentes Pessoais ";
    m_dicionarioSiglas[" ef "] = " Exame Físico ";
    m_dicionarioSiglas[" hd "] = " Hipótese Diagnóstica ";
    m_dicionarioSiglas[" ev "] = " Evolução Clínica ";
    m_dicionarioSiglas[" pc "] = " Plano de Conduta ";
}

#include "middleware/gerenciador_dicionario.hpp"

void SanitizadorMedico::carregarSiglasJson() {
    GerenciadorDicionario dict;
    QString caminho = dict.getCaminhoSiglas();

    QFile file(caminho);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning()
            << "SanitizadorMedico: Falha ao abrir arquivo local de siglas. Tentando recurso...";
        file.setFileName(":/data/siglas.json");
        if (!file.open(QIODevice::ReadOnly))
            return;
    }

    QByteArray data = file.readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) {
        qWarning() << "SanitizadorMedico: JSON de siglas em formato inválido";
        return;
    }

    QJsonArray array = doc.array();
    int carregadas = 0;
    for (const QJsonValue val : array) {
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

void SanitizadorMedico::carregarDicionarioCustom(const QStringList& termos) {
    // Termos custom (medicamentos/siglas que o médico adicionou via Wizard) têm
    // PRIORIDADE: são protegidos da expansão automática de siglas. Ex.: se o
    // médico cadastra um medicamento cujo nome colida com uma sigla padrão, o
    // nome do medicamento NÃO deve ser desfigurado.
    //
    // Guardamos a forma lowercase (a expansão usa CaseInsensitiveOption) para
    // comparar com a chave da sigla. Não logamos os termos (vocabulário técnico,
    // não PII, mas mantemos a disciplina de não emitir conteúdo de dicionário).
    int adicionados = 0;
    for (const QString& t : termos) {
        const QString limpo = t.trimmed();
        if (limpo.isEmpty())
            continue;
        m_termosCustom.insert(limpo.toLower());
        ++adicionados;
    }
    qDebug() << "SanitizadorMedico:" << adicionados
             << "termos custom carregados (protegidos da expansão).";
}

QString SanitizadorMedico::processar(const QString& texto) {
    if (texto.isEmpty())
        return texto;

    QString resultado = texto;

    // 1. Normalização de caixa (o Whisper às vezes varia)
    // Mantemos o case original mas aplicamos as siglas de forma inteligente

    // 2. Expansão de siglas baseada em regex para evitar substituir partes de palavras.
    //    Prioridade do dicionário custom: se a chave da sigla colide com um termo
    //    que o médico cadastrou (medicamento/sigla custom), NÃO expandimos —
    //    preservamos o termo do usuário verbatim.
    for (auto it = m_dicionarioSiglas.cbegin(); it != m_dicionarioSiglas.cend(); ++it) {
        const QString chave = it.key().trimmed();
        if (m_termosCustom.contains(chave.toLower())) {
            continue; // termo custom tem prioridade — não expande
        }
        QRegularExpression re("\\b" + QRegularExpression::escape(chave) + "\\b",
                              QRegularExpression::CaseInsensitiveOption);
        resultado.replace(re, it.value().trimmed());
    }

    // 3. Correção de pontuação básica para relatórios
    resultado = corrigirPontuacao(resultado);

    return resultado;
}

QString SanitizadorMedico::processarPontuacao(const QString& texto) {
    // Wrapper público não-destrutivo (ID-325): aplica SÓ a correção de pontuação/
    // capitalização, SEM a expansão de siglas de processar(). Usado no pipeline de
    // transcrição — a expansão automática de siglas é destrutiva para siglas curtas
    // que colidem com palavras pt-BR (ex.: "na" → "Narcóticos Anônimos"). A carga do
    // dicionário de siglas permanece intacta (futuro opt-in de expansão controlada).
    if (texto.isEmpty())
        return texto;
    return corrigirPontuacao(texto);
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
