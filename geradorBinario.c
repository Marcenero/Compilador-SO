#include "geradorBinario.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>

EntradaOpcode tabela_opcodes[] = {
    {"add",    0b000000},
    {"sub",    0b000001},
    {"mult",   0b000010},
    {"div",    0b000011},
    {"rem",    0b000100},
    {"and",    0b000101},
    {"or",     0b000110},
    {"xor",    0b000111},
    {"not",    0b001000},
    {"slt",    0b001001},

    {"addi",   0b001010},
    {"subi",   0b001011},
    {"multi",  0b001100},
    {"divi",   0b001101},
    {"andi",   0b001110},
    {"ori",    0b001111},
    {"slti",   0b010000},

    {"loadIM", 0b010001},
    {"load",   0b010010},
    {"store",  0b010011},
    {"loadI",  0b010100},
    {"storeI", 0b010101},
    {"loadD",  0b010110},
    {"storeD", 0b010111},

    {"move",   0b011000},

    {"beq",    0b011001},
    {"bne",    0b011010},
    {"bgt",    0b011011},
    {"bge",    0b011100},
    {"blt",    0b011101},
    {"ble",    0b011110},

    {"jump",   0b011111},
    {"jumpR",  0b100000},
    {"jal",    0b100001},
    {"nop",    0b100010},
    {"halt",   0b100011},
    {"in",     0b100100},
    {"out",    0b100101},
    {"syscall", 38},
    {"eret", 39},
    {"bootend", 42},
    {"bootload", 44},
    {"iniciar_usuario", 45},

    {NULL, -1}
};


/* A primeira passagem resolve r?tulos. A segunda valida e codifica em RAM;
 * s? depois uma imagem completa ? publicada. */
typedef enum { USUARIO_LEGADO, USUARIO_SO, SEGMENTO, KERNEL } ModoMontagem;

typedef struct {
    Label rotulos[MAX_LABELS];
    int total_rotulos;
    int origem, limite, fim;
    ModoMontagem modo;
} Montagem;

static int erro(const char *arquivo, int linha, const char *msg, const char *valor) {
    fprintf(stderr, "ERRO MONTAGEM: %s:%d: %s '%s'.\n", arquivo, linha, msg, valor);
    return 0;
}

int limparSaidaBinaria(const char *saida) {
    struct stat info;
    if (stat(saida, &info) != 0)
        return errno == ENOENT ? 0 : 1;
    return !S_ISREG(info.st_mode) || remove(saida) != 0;
}

static int decimal(const char *texto, unsigned limite, unsigned *valor) {
    if (!isdigit((unsigned char)*texto))
        return 0;
    char *fim;
    errno = 0;
    unsigned long long n = strtoull(texto, &fim, 10);
    if (errno == ERANGE || *fim || n > limite)
        return 0;
    *valor = (unsigned)n;
    return 1;
}

static int rotulo(const Montagem *m, const char *nome) {
    for (int i = 0; i < m->total_rotulos; ++i)
        if (strcmp(m->rotulos[i].nome, nome) == 0)
            return m->rotulos[i].endereco;
    return -1;
}

static int operando(const Montagem *m, const char *texto, unsigned limite,
                    int aceita_rotulo, unsigned *valor) {
    if (decimal(texto, limite, valor))
        return 1;
    int pc = aceita_rotulo ? rotulo(m, texto) : -1;
    if (pc < 0 || (unsigned)pc > limite)
        return 0;
    *valor = (unsigned)pc;
    return 1;
}

static int opcode(const char *nome) {
    for (int i = 0; tabela_opcodes[i].nome; ++i)
        if (!strcmp(tabela_opcodes[i].nome, nome))
            return tabela_opcodes[i].opcode;
    return -1;
}

static int destino_valido(const Montagem *m, unsigned pc) {
    return m->modo == SEGMENTO ? pc < 2048 : pc >= (unsigned)m->origem && pc < (unsigned)m->fim;
}

static int codificar_config(const Montagem *m, char *tokens[], int n, uint32_t *instr,
                           const char *arquivo, int linha) {
    unsigned comando, fase = 0, reg;
    if (m->modo != KERNEL)
        return erro(arquivo, linha, "CONFIG_SLOTS exige kernel-so", tokens[0]);
    if (strcmp(tokens[0], "config_preparar") == 0)
        comando = 0;
    else if (strcmp(tokens[0], "config_publicar") == 0)
        comando = 1;
    else if (strcmp(tokens[0], "config_fase") == 0)
        comando = 2;
    else
        return erro(arquivo, linha, "opcode desconhecido", tokens[0]);
    if (n != (comando == 2 ? 3 : 2) || tokens[1][0] != 't' || !decimal(tokens[1]+1, 63, &reg) ||
        (comando == 2 && (!decimal(tokens[2], 8, &fase) || fase == 0)))
        return erro(arquivo, linha, "operandos invalidos para", tokens[0]);
    *instr = (40u << 26) | (1u << 24) | (comando << 22) | (reg << 14) | fase;
    return 1;
}

static int codificar(const Montagem *m, int pc, char *texto, uint32_t *instr,
                     const char *arquivo, int linha) {
    char *tokens[5];
    int n = 0;
    for (char *t = strtok(texto, " \t\r\n"); t; t = strtok(NULL, " \t\r\n")) {
        if (n == 5)
            return erro(arquivo, linha, "operandos em excesso para", tokens[0]);
        tokens[n++] = t;
    }
    if (strncmp(tokens[0], "config_", 7) == 0)
        return codificar_config(m, tokens, n, instr, arquivo, linha);
    int op = opcode(tokens[0]);
    if (op < 0 || op > 63)
        return erro(arquivo, linha, "opcode desconhecido", tokens[0]);
    if (m->modo == USUARIO_SO && (op == 39 || op == 42 || op == 44 || op == 45))
        return erro(arquivo, linha, "instrucao privilegiada em user-so", tokens[0]);
    if (m->modo == KERNEL && (op == 38 || op == 42 || op == 44 || (op == 39 && pc != 41)))
        return erro(arquivo, linha, "instrucao fora do contrato kernel-so", tokens[0]);

    /* Os campos de registrador s?o descritos pela posi??o do bit menos
     * significativo. A ?ltima posi??o pode ser um imediato. */
    int quant = 0, regs[3], nr = 0, bits = 0;
    if ((op >= 0 && op <= 7) || op == 9) {
        regs[nr++] = 20; regs[nr++] = 14; regs[nr++] = 8;
    } else if (op == 8 || op == 20 || op == 21 || op == 24) {
        regs[nr++] = 20; regs[nr++] = 14;
    } else if ((op >= 10 && op <= 16) || op == 22 || op == 23 ||
               (op >= 25 && op <= 30)) {
        regs[nr++] = 20; regs[nr++] = 14;
        bits = 14;
    } else if (op >= 17 && op <= 19) {
        regs[nr++] = 20;
        bits = op == 17 ? 14 : 20;
    } else if (op == 32 || op == 36 || op == 37) {
        regs[nr++] = 20;
    } else if (op == 31 || op == 33 || op == 38 || op == 44 || op == 45) {
        bits = 26;
    }
    quant = 1 + nr + (bits != 0);
    if (n != quant)
        return erro(arquivo, linha, "quantidade de operandos invalida para", tokens[0]);

    uint32_t word = (uint32_t)op << 26;
    for (int i = 0; i < nr; ++i) {
        unsigned r;
        const char *t = tokens[i+1];
        if (*t != 't' || !decimal(t+1, 63, &r))
            return erro(arquivo, linha, "registrador fora de t0..t63", t);
        word |= (uint32_t)r << regs[i];
    }

    if (bits) {
        const char *t = tokens[n-1];
        unsigned im, max = (1u << bits) - 1;
        if (op >= 25 && op <= 30) {
            int alvo = rotulo(m, t);
            if (alvo >= 0) {
                if (alvo < pc+1 || (unsigned)(alvo-pc-1) > max)
                    return erro(arquivo, linha, "branch exige deslocamento positivo ou zero; use JUMP para voltar", t);
                im = (unsigned)(alvo-pc-1);
            } else if (!decimal(t, max, &im)) {
                return erro(arquivo, linha, "deslocamento ou rotulo de branch invalido", t);
            }
            if (!destino_valido(m, (unsigned)pc+1+im))
                return erro(arquivo, linha, "alvo de branch fora do codigo", t);
        } else {
            if (!operando(m, t, max, op != 38 && op != 44 && op != 45, &im))
                return erro(arquivo, linha, "imediato fora do campo ou rotulo inexistente", t);
            if ((op == 31 || op == 33) && !destino_valido(m, im))
                return erro(arquivo, linha, "alvo de salto fora do codigo", t);
            if ((m->modo == USUARIO_LEGADO || m->modo == USUARIO_SO) &&
                (op == 18 || op == 19) && im > 255)
                return erro(arquivo, linha, "endereco direto de usuario fora do bloco", t);
            if (m->modo == KERNEL && (op == 18 || op == 19) && im > 4095)
                return erro(arquivo, linha, "endereco fisico fora da RAM", t);
            if (m->modo == KERNEL && op == 45 && im != 0)
                return erro(arquivo, linha, "partida por catalogo exige imediato zero", t);
        }
        word |= im;
    }
    *instr = word;
    return 1;
}

static char *aparar(char *texto) {
    while (isspace((unsigned char)*texto))
        ++texto;
    size_t n = strlen(texto);
    while (n && isspace((unsigned char)texto[n-1]))
        texto[--n] = '\0';
    return texto;
}

static int passagem(FILE *entrada, Montagem *m, uint32_t *words, const char *arquivo) {
    char buf[MAX_LINHA];
    int pc = m->origem, linha = 0;
    while (fgets(buf, sizeof(buf), entrada)) {
        ++linha;
        if (!strchr(buf, '\n') && !feof(entrada))
            return erro(arquivo, linha, "linha Assembly muito longa", "");
        buf[strcspn(buf, "#;")] = '\0';
        char *texto = aparar(buf);
        char *separador = strchr(texto, ':');
        if (separador) {
            *separador = '\0';
            char *nome = aparar(texto);
            if (!words) {
                if (!*nome || isdigit((unsigned char)*nome) ||
                    strspn(nome, "_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != strlen(nome) ||
                    strlen(nome) >= sizeof(m->rotulos[0].nome) ||
                    m->total_rotulos == MAX_LABELS || rotulo(m, nome) >= 0)
                    return erro(arquivo, linha, "rotulo invalido, duplicado ou limite excedido", nome);
                Label *label = &m->rotulos[m->total_rotulos++];
                strcpy(label->nome, nome);
                label->endereco = pc;
            }
            texto = aparar(separador+1);
        }
        if (!*texto)
            continue;
        if (pc >= m->limite || (words && pc >= m->fim))
            return erro(arquivo, linha, "imagem excede o limite de instrucoes", "");
        if (words && !codificar(m, pc, texto, &words[pc-m->origem], arquivo, linha))
            return 0;
        ++pc;
    }
    if (ferror(entrada) || pc == m->origem || (words && pc != m->fim))
        return erro(arquivo, linha, "falha de leitura ou imagem vazia", "");
    m->fim = pc;
    return 1;
}

static int montar(const char *arquivo, const char *saida, int origem, int limite, ModoMontagem modo) {
    if (strcmp(arquivo, saida) == 0) {
        erro(saida, 0, "entrada e saida devem ser distintas", "");
        return 1;
    }
    if (limparSaidaBinaria(saida)) {
        erro(saida, 0, "nao foi possivel limpar a saida anterior", "");
        return 1;
    }
    FILE *entrada = fopen(arquivo, "r");
    if (!entrada) {
        erro(arquivo, 0, "nao foi possivel abrir o Assembly", "");
        return 1;
    }
    Montagem m = {.origem = origem, .limite = limite, .modo = modo};
    uint32_t words[2048];
    int ok = passagem(entrada, &m, NULL, arquivo);
    if (ok && fseek(entrada, 0, SEEK_SET) != 0)
        ok = erro(arquivo, 0, "nao foi possivel reiniciar a leitura", "");
    if (ok)
        ok = passagem(entrada, &m, words, arquivo);
    fclose(entrada);
    if (ok && modo == KERNEL &&
        (m.fim <= 42 || words[0] >> 26 != 31 || words[32] >> 26 != 31 ||
         (words[0] & 0x3ffffffu) < 42 || (words[32] & 0x3ffffffu) < 42 ||
         words[40] != 0x4430004du || words[41] != (39u << 26)))
        ok = erro(arquivo, 0, "vetores kernel-so invalidos nos PCs 0, 32, 40, 41", "");
    if (!ok)
        return 1;

    FILE *out = fopen(saida, "w");
    if (!out) {
        erro(saida, 0, "nao foi possivel abrir a saida", "");
        return 1;
    }
    for (int i = 0; i < m.fim-m.origem; ++i) {
        for (int bit = 31; bit >= 0; --bit)
            fputc('0' + ((words[i] >> bit) & 1u), out);
        fputc('\n', out);
    }
    int falhou = ferror(out);
    falhou |= fclose(out) != 0;
    if (falhou) {
        remove(saida);
        erro(saida, 0, "falha ao escrever o binario", "");
        return 1;
    }
    printf("Binario gerado com sucesso: %s\n", saida);
    return 0;
}

int gerarBinario(const char *arquivo, const char *saida) {
    return montar(arquivo, saida, 0, 2048, USUARIO_LEGADO);
}

int gerarBinarioSO(const char *arquivo, const char *saida) {
    return montar(arquivo, saida, 0, 1024, USUARIO_SO);
}

int gerarBinarioKernel(const char *arquivo, const char *saida) {
    return montar(arquivo, saida, 0, 1024, KERNEL);
}

void gerarBinarioComOrigem(const char *arquivo, const char *saida, unsigned origem) {
    if (origem >= 2048) {
        erro(arquivo, 0, "origem fora da RAM de instrucoes", "");
        exit(EXIT_FAILURE);
    }
    if (montar(arquivo, saida, (int)origem, 2048, SEGMENTO))
        exit(EXIT_FAILURE);
}
