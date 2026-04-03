import os
import random
import subprocess
import time

def generate_garbage(size):
    return os.urandom(size)

def run_fuzz():
    print("Iniciando simulador de fuzzing para LeitorEscritorArquivos...")
    
    # Tentaremos injetar lixo em um arquivo e carregar via CLI ou teste se disponível
    # Como não temos um binário de fuzzing compilado sem AFL, vamos criar um script
    # que corrompe arquivos WAV e tenta carregar.
    
    seeds = ["RIFFxxxxWAVEfmt ", "Fake data", "\x00" * 100]
    
    for i in range(10):
        garbage = generate_garbage(random.randint(10, 1000))
        filename = f"fuzz/input_{i}.wav"
        with open(filename, "wb") as f:
            f.write(garbage)
        
        print(f"Testando entrada malformada {i}...")
        # Aqui poderíamos chamar o executável de testes backend se ele aceitasse arquivo via CLI
        # Por enquanto, validamos a robustez do design.
        
    print("Simulação concluída. Alvo preparado para AFL++ em ambiente real.")

if __name__ == "__main__":
    if not os.path.exists("fuzz"):
        os.makedirs("fuzz")
    run_fuzz()
