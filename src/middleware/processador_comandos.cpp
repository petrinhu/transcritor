#include "middleware/processador_comandos.hpp"
#include <QDebug>
#include <QRegularExpression>

ProcessadorComandos::ProcessadorComandos(QObject* parent)
    : IProcessadorComandos(parent), m_emLista(false) {
    inicializarDicionario();
}

void ProcessadorComandos::inicializarDicionario() {
    // Comandos de Pontuação
    m_comandosEstruturais[" ponto "] = ". ";
    m_comandosEstruturais[" ponto final "] = ". ";
    m_comandosEstruturais[" vírgula "] = ", ";
    m_comandosEstruturais[" dois pontos "] = ": ";
    m_comandosEstruturais[" ponto e vírgula "] = "; ";
    m_comandosEstruturais[" interrogação "] = "? ";
    m_comandosEstruturais[" ponto de interrogação "] = "? ";
    m_comandosEstruturais[" exclamação "] = "! ";
    m_comandosEstruturais[" ponto de exclamação "] = "! ";

    // Comandos de Estrutura
    m_comandosEstruturais[" novo parágrafo "] = "\n\n";
    m_comandosEstruturais[" parágrafo "] = "\n\n"; // ID-38: alias curto
    m_comandosEstruturais[" nova linha "] = "\n";
    m_comandosEstruturais[" pular linha "] = "\n";

    // ID-38: parênteses ditados. Sem espaço à direita do abre / à esquerda do
    // fecha — a limpeza de pontuação no final de processar() reabsorve sobras.
    m_comandosEstruturais[" abre parênteses "] = " (";
    m_comandosEstruturais[" abrir parênteses "] = " (";
    m_comandosEstruturais[" fecha parênteses "] = ") ";
    m_comandosEstruturais[" fechar parênteses "] = ") ";

    // Mapeamento de Seções Médicas (para conversão rápida)
    m_comandosEstruturais[" queixa principal "] = "\n\n## QUEIXA PRINCIPAL\n";
    m_comandosEstruturais[" histórico da doença "] = "\n\n## H.D.A.\n";
    // ID-38: aliases de HDA — "história da doença atual" / "história da doença".
    m_comandosEstruturais[" história da doença atual "] = "\n\n## H.D.A.\n";
    m_comandosEstruturais[" história da doença "] = "\n\n## H.D.A.\n";
    m_comandosEstruturais[" hda "] = "\n\n## H.D.A.\n";
    // ID-38: "antecedentes" genérico (sem qualificador pessoais/familiares).
    // As variantes compostas continuam pegando seu próprio valor; o genérico
    // serve quando o médico dita só "antecedentes".
    m_comandosEstruturais[" antecedentes "] = "\n\n## ANTECEDENTES\n";
    m_comandosEstruturais[" antecedentes pessoais "] = "\n\n## ANTECEDENTES PESSOAIS\n";
    m_comandosEstruturais[" antecedentes familiares "] = "\n\n## ANTECEDENTES FAMILIARES\n";
    m_comandosEstruturais[" exame físico "] = "\n\n## EXAME FÍSICO\n";
    m_comandosEstruturais[" hipótese diagnóstica "] = "\n\n## HIPÓTESE DIAGNÓSTICA\n";
    m_comandosEstruturais[" conduta "] = "\n\n## CONDUTA\n";
    m_comandosEstruturais[" plano de conduta "] = "\n\n## CONDUTA\n"; // ID-38: alias
    m_comandosEstruturais[" prescrição "] = "\n\n## PRESCRIÇÃO\n";
    // ID-38 FIX: chave era "evoluçao" (sem til) e NUNCA casava "evolução" ditado
    // — a regex \bevoluçao\b não bate \bevolução\b. Seção de evolução estava morta.
    m_comandosEstruturais[" evolução "] = "\n\n## EVOLUÇÃO\n";
    m_comandosEstruturais[" evolução clínica "] = "\n\n## EVOLUÇÃO\n"; // ID-38: alias

    // ID-38: Números por extenso → dígito (suporte a dosagem ditada:
    // "dois comprimidos", "três vezes ao dia"). Mapa SEPARADO, aplicado APÓS os
    // comandos estruturais (ver processarNumeros / nota no header) para não
    // colidir com comandos compostos como "dois pontos". \b protege substrings
    // ("um" não casa "comum"/"documento"; "dez" não casa "dezembro").
    m_numerosPorExtenso[" zero "] = "0";
    m_numerosPorExtenso[" um "] = "1";
    m_numerosPorExtenso[" dois "] = "2";
    m_numerosPorExtenso[" três "] = "3";
    m_numerosPorExtenso[" quatro "] = "4";
    m_numerosPorExtenso[" cinco "] = "5";
    m_numerosPorExtenso[" seis "] = "6";
    m_numerosPorExtenso[" sete "] = "7";
    m_numerosPorExtenso[" oito "] = "8";
    m_numerosPorExtenso[" nove "] = "9";
    m_numerosPorExtenso[" dez "] = "10";
}

QString ProcessadorComandos::processar(const QString& texto) {
    if (texto.isEmpty())
        return texto;

    QString textoNormalizado = " " + texto.trimmed().toLower() + " ";

    // 1. Verificar comandos de ação pura (se o texto contém apenas o comando)
    if (textoNormalizado.contains(" apagar tudo ") || textoNormalizado.contains(" limpar tudo ")) {
        emit comandoLimparSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" copiar tudo ") ||
        textoNormalizado.contains(" copiar transcrição ")) {
        emit comandoCopiarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" salvar transcrição ") ||
        textoNormalizado.contains(" exportar tudo ")) {
        emit comandoSalvarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" pausar gravação ") ||
        textoNormalizado.contains(" suspender gravação ")) {
        emit pausarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" continuar gravação ") ||
        textoNormalizado.contains(" retomar gravação ")) {
        emit continuarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" apagar última ") ||
        textoNormalizado.contains(" apagar frase ") ||
        textoNormalizado.contains(" apagar anterior ") ||
        textoNormalizado.contains(" corrigir anterior ")) {
        emit apagarUltimaSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" abrir ajuda ") ||
        textoNormalizado.contains(" mostrar manual ") ||
        textoNormalizado.contains(" abrir manual ") ||
        textoNormalizado.contains(" comando de ajuda ")) {
        emit ajudaSolicitada();
        return QString();
    }

    // 2. Processar Seções (ex: "nova seção identificação")
    QString resultado = processarSecoes(texto);

    // 3. Processar Listas (ex: "iniciar lista", "próximo item")
    resultado = processarListas(resultado);

    // 4. Substituir comandos estruturais dentro do texto (pontuação, etc)
    for (auto it = m_comandosEstruturais.cbegin(); it != m_comandosEstruturais.cend(); ++it) {
        QRegularExpression re("\\b" + it.key().trimmed() + "\\b",
                              QRegularExpression::CaseInsensitiveOption);
        resultado.replace(re, it.value());
    }

    // 5. Números por extenso → dígito. DEPOIS dos estruturais para não quebrar
    //    comandos compostos ("dois pontos" já virou ":" antes de "dois"→"2").
    resultado = processarNumeros(resultado);

    // Limpeza de espaços extras.
    // ID-38 FIX: colapsar APENAS whitespace horizontal ([ \t]) — NÃO \s+, que
    // engloba \n e destruiria os comandos "nova linha"/"parágrafo"/seções
    // (toda quebra virava espaço). [^\S\n] = whitespace exceto a quebra de linha.
    resultado.replace(QRegularExpression("[^\\S\\n]+"), " ");
    // Remove espaço horizontal imediatamente antes de pontuação (não toca \n).
    resultado.replace(QRegularExpression("[^\\S\\n]+([\\.,;:!\\?])"), "\\1");
    // Colapsa runs de 3+ quebras de linha em no máximo duas (limite de parágrafo).
    resultado.replace(QRegularExpression("\\n{3,}"), "\n\n");
    // Apara espaços horizontais nas bordas de cada linha sem comer as quebras.
    resultado.replace(QRegularExpression("[^\\S\\n]*\\n[^\\S\\n]*"), "\n");

    return resultado.trimmed();
}

QString ProcessadorComandos::processarSecoes(const QString& texto) {
    QString res = texto;
    // Regex para detectar "nova seção [nome]" ou "título [nome]"
    QRegularExpression re("(?:nova seção|seção|título)\\s+([\\w\\s]+)",
                          QRegularExpression::CaseInsensitiveOption);

    auto match = re.globalMatch(res);
    while (match.hasNext()) {
        auto m = match.next();
        QString nomeSecao = m.captured(1).trimmed().toUpper();
        res.replace(m.captured(0), "\n\n## " + nomeSecao + "\n");
    }
    return res;
}

QString ProcessadorComandos::processarListas(const QString& texto) {
    QString res = texto;

    // Iniciar lista
    if (res.contains("iniciar lista", Qt::CaseInsensitive) ||
        res.contains("começar lista", Qt::CaseInsensitive)) {
        m_emLista = true;
        res.replace(QRegularExpression("(?:iniciar|começar) lista",
                                       QRegularExpression::CaseInsensitiveOption),
                    "\n\n- ");
    }

    // Próximo item
    if (m_emLista && (res.contains("próximo item", Qt::CaseInsensitive) ||
                      res.contains("novo item", Qt::CaseInsensitive))) {
        res.replace(
            QRegularExpression("(?:próximo|novo) item", QRegularExpression::CaseInsensitiveOption),
            "\n- ");
    }

    // Fim da lista
    if (res.contains("encerrar lista", Qt::CaseInsensitive) ||
        res.contains("fim da lista", Qt::CaseInsensitive)) {
        m_emLista = false;
        res.replace(QRegularExpression("(?:encerrar|fim da) lista",
                                       QRegularExpression::CaseInsensitiveOption),
                    "\n\n");
    }

    return res;
}

// ID-38: substitui numerais por extenso (zero..dez) pelo dígito correspondente.
// \b nas duas pontas evita atingir substrings ("um" em "comum", "dez" em
// "dezembro", "seis" em "seiscentos"). CaseInsensitive porque o texto pode vir
// capitalizado. Aplicado APÓS o loop estrutural (ver processar() passo 5).
QString ProcessadorComandos::processarNumeros(const QString& texto) {
    QString res = texto;
    for (auto it = m_numerosPorExtenso.cbegin(); it != m_numerosPorExtenso.cend(); ++it) {
        QRegularExpression re("\\b" + it.key().trimmed() + "\\b",
                              QRegularExpression::CaseInsensitiveOption);
        res.replace(re, it.value());
    }
    return res;
}
