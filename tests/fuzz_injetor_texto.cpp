/**
 * @file fuzz_injetor_texto.cpp
 * @brief Harness de fuzzing (libFuzzer/AFL++) para InjetorTexto (ID-40) — W4 T11.
 *
 * ============================================================================
 *  ⚠️  AVISO DE SEGURANÇA — LEIA ANTES DE EXECUTAR  ⚠️
 * ============================================================================
 * O InjetorTexto, quando o backend `org.kde.KWin.FakeInput` está VIVO, injeta
 * Ctrl+V sintético na JANELA ATIVA do compositor. Fuzzar com FakeInput vivo
 * digitaria bytes ARBITRÁRIOS na sessão real do usuário (campos abertos,
 * terminais, navegadores), poderia disparar atalhos destrutivos e poluiria o
 * histórico do clipboard com lixo / PII. ISSO É INACEITÁVEL.
 *
 * GUARDRAIL (fail-secure): o harness ABORTA IMEDIATAMENTE no topo de cada
 * iteração se `InjetorTexto().disponivel() == true`. Só prossegue quando o
 * DBus FakeInput está AUSENTE (ambiente headless/CI), caso em que `injetarTexto`
 * retorna cedo sem tocar o DBus real — exercitando apenas a lógica de
 * validação/sanitização (decode de bytes → QString, guarda de string vazia,
 * caminho de no-op sem backend).
 *
 * ----------------------------------------------------------------------------
 * COMO EXECUTAR DE FORMA SEGURA
 * ----------------------------------------------------------------------------
 * 1) CI / headless (RECOMENDADO — sem FakeInput, guardrail garante no-op):
 *      env -u WAYLAND_DISPLAY -u DISPLAY \
 *          DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
 *          QT_QPA_PLATFORM=offscreen \
 *          ./fuzz_injetor_texto -runs=100000
 *
 *    ATENÇÃO (validado no smoke W4 T11): `QT_QPA_PLATFORM=offscreen` SOZINHO
 *    NÃO basta — a plataforma offscreen afeta só o display; o DBus session bus
 *    continua acessível e o FakeInput do KWin permanece VIVO (`disponivel()`
 *    retorna true mesmo em offscreen, numa máquina com sessão KDE). Para
 *    `disponivel()==false` é preciso que NÃO haja session bus do KWin: ou rode
 *    num runner de CI sem sessão de desktop, ou aponte o DBus para um socket
 *    inexistente como acima. Aí `disponivel()==false` e o fuzzer cobre o
 *    decode/validação SEM nenhum efeito colateral no sistema.
 *
 *    O guardrail no topo de LLVMFuzzerTestOneInput é a defesa primária: se o
 *    binário for executado por engano numa sessão com FakeInput vivo, cada
 *    iteração ABORTA antes de qualquer injeção (nenhum byte chega ao DBus).
 *
 * 2) Para exercitar o caminho de injeção REAL com FakeInput (NUNCA na sessão
 *    de trabalho): use um compositor descartável e isolado, por exemplo um
 *    KWin/Weston headless dentro de container com XDG_RUNTIME_DIR próprio:
 *      DISPLAY=:99 xvfb-run -a ./fuzz_injetor_texto
 *    ou um KWin wayland headless dedicado num namespace isolado. Mesmo nesse
 *    cenário o guardrail abaixo aborta — para fuzzar a injeção real é preciso
 *    REMOVER conscientemente o guardrail e aceitar que os eventos sintéticos
 *    vão para a janela ativa DAQUELE compositor descartável, jamais a real.
 *
 * POR QUE NÃO RODAR NA SESSÃO REAL: cada KeyPress/KeyRelease com bytes
 * aleatórios chega na janela ativa do usuário — risco de dados inseridos em
 * campos abertos, atalhos disparados e crash de aplicativos de terceiros.
 *
 * ----------------------------------------------------------------------------
 * COMPILAÇÃO (manual — não está no CMakeLists, como fuzz_leitor.cpp):
 * ----------------------------------------------------------------------------
 *   # gera o moc do QObject InjetorTexto:
 *   /usr/lib64/qt6/libexec/moc include/middleware/injetor_texto.hpp \
 *       -o build/moc_injetor_texto.cpp
 *
 *   clang++ -std=c++23 -g -O1 -fsanitize=fuzzer,address,undefined \
 *       -Iinclude \
 *       $(pkg-config --cflags Qt6Core Qt6Gui Qt6DBus) \
 *       tests/fuzz_injetor_texto.cpp src/middleware/injetor_texto.cpp \
 *       build/moc_injetor_texto.cpp \
 *       $(pkg-config --libs Qt6Core Qt6Gui Qt6DBus) \
 *       -o build/fuzz_injetor_texto
 * ============================================================================
 */

#include <cstddef>
#include <cstdint>

#include <QByteArray>
#include <QGuiApplication>
#include <QString>

#include "middleware/injetor_texto.hpp"

// ---------------------------------------------------------------------------
// QGuiApplication único para todo o processo de fuzzing.
//
// InjetorTexto usa QGuiApplication::clipboard() no caminho de colagem; mesmo
// com o guardrail impedindo a injeção real, instanciar QGuiApplication uma vez
// dá um ambiente Qt consistente para QString/QMimeData. Em CI use
// QT_QPA_PLATFORM=offscreen para não exigir display.
// ---------------------------------------------------------------------------
static QGuiApplication& fuzzApp() {
    static int argc = 1;
    static char arg0[] = "fuzz_injetor_texto";
    static char* argv[] = {arg0, nullptr};
    static QGuiApplication app(argc, argv);
    return app;
}

// libFuzzer / AFL++ target function.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size) {
    // Garante QGuiApplication vivo antes de qualquer uso de Qt.
    (void)fuzzApp();

    // -----------------------------------------------------------------------
    // GUARDRAIL FAIL-SECURE: NUNCA fuzzar com FakeInput vivo.
    // Se o backend DBus está disponível, abortar a iteração imediatamente.
    // Isto roda ANTES de decodificar qualquer byte do fuzzer, garantindo que
    // nenhum dado aleatório chegue ao caminho de injeção quando o backend
    // estiver presente (ex.: alguém rodou o binário na sessão KDE real).
    // -----------------------------------------------------------------------
    {
        InjetorTexto sonda;          // construtor: tenta detectar/autenticar FakeInput
        if (sonda.disponivel())      // backend vivo → digitaria na janela ativa
            return 0;                // ABORTA: jamais fuzzar contra FakeInput real
    }

    if (Size == 0)
        return 0;

    // -----------------------------------------------------------------------
    // (a) Decode dos bytes do fuzzer → QString de comprimento variável.
    // fromUtf8 cobre payloads válidos e sequências UTF-8 malformadas (o
    // decoder do Qt insere U+FFFD em bytes inválidos — exercita o caminho de
    // texto não confiável, como uma transcrição arbitrária chegaria).
    // -----------------------------------------------------------------------
    const QString texto =
        QString::fromUtf8(reinterpret_cast<const char*>(Data),
                          static_cast<int>(Size));

    // -----------------------------------------------------------------------
    // (b) Chama injetarTexto: com disponivel()==false, NÃO acessa o DBus real.
    // O alvo é a lógica anterior à injeção (guarda de vazio, no-op sem backend)
    // e a robustez do decode acima. Deve retornar sem crash para qualquer
    // entrada.
    // -----------------------------------------------------------------------
    InjetorTexto injetor;
    injetor.injetarTexto(texto);

    // Também exercita explicitamente a borda de string vazia (caminho isEmpty).
    injetor.injetarTexto(QString());

    // -----------------------------------------------------------------------
    // (c) Verificação de não-vazamento de PII:
    // após o ciclo, o injetor é destruído ao sair do escopo. O destrutor de
    // InjetorTexto restaura/limpa o clipboard se houver restauro pendente,
    // zerando m_clipboardBackup. Como aqui disponivel()==false, colarViaClipboard
    // sequer roda e nenhum backup é capturado — não há PII residual a vazar.
    // (m_clipboardBackup é privado; a invariante "limpo" é garantida por design
    //  do destrutor + ausência de backend. Ver test_injetor_texto.cpp para a
    //  cobertura funcional dos guards e a documentação da invariante.)
    // -----------------------------------------------------------------------

    return 0;
}
