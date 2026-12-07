
module memoriaInstrucoes
#(
    parameter DATA_WIDTH = 32,
    parameter ADDR_WIDTH = 11, // Suporte para ate 2048 instrucoes
    parameter INIT_FILE = "C:/Users/ohnom/OneDrive/Desktop/ProjetoCompiladoresAtualizado/algoritmos/gcdBin.txt"
)
(
    input wire clk,

    // Leitura de instrucoes pela CPU
    input wire [DATA_WIDTH-1:0] valor_pc,
    output wire [DATA_WIDTH-1:0] instrucao,

    // Escrita de instrucoes pelo carregador
    input wire habilita_escrita,
    input wire [ADDR_WIDTH-1:0] endereco_escrita,
    input wire [DATA_WIDTH-1:0] dado_escrita
);

    // Quantidade total de posicoes da memoria
    localparam integer PROFUNDIDADE = (1 << ADDR_WIDTH);

    // Memoria de instrucoes
    reg [DATA_WIDTH-1:0] mem [0:PROFUNDIDADE-1];

    // Inicializacao opcional por arquivo
    initial begin
        if (INIT_FILE != "")
            $readmemb(INIT_FILE, mem);
    end

    // Escrita sincrona pelo carregador
    always @(posedge clk) begin
        if (habilita_escrita)
            mem[endereco_escrita] <= dado_escrita;
    end

    // Leitura assincrona pela CPU
    assign instrucao = (valor_pc < PROFUNDIDADE)
        ? mem[valor_pc[ADDR_WIDTH-1:0]]
        : {DATA_WIDTH{1'b0}};
endmodule