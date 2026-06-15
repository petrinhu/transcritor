#include "backend/leitor_escritor_arquivos.hpp"
#include <QCoreApplication>
#include <QString>
#include <iostream>
#include <vector>

// AFL++ target function
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size) {
    if (Size == 0)
        return 0;

    // Precisamos de um QCoreApplication para QString e outros componentes Qt
    int argc = 0;
    char* argv[] = {nullptr};
    static QCoreApplication app(argc, argv);

    // Criar um arquivo temporário com os dados do fuzzer
    QString tempPath = "fuzz_input.tmp";
    FILE* f = fopen(tempPath.toStdString().c_str(), "wb");
    if (!f)
        return 0;
    fwrite(Data, 1, Size, f);
    fclose(f);

    try {
        LeitorEscritorArquivos leitor;
        // Tenta carregar o áudio (isso vai disparar o FFmpeg internamente)
        auto dados = leitor.carregarAudio(tempPath);
    } catch (...) {
        // Ignorar exceções controladas, o fuzzer busca CRASHES/SEGFAULTS
    }

    return 0;
}
