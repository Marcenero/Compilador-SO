module MemoriaDados #(
    parameter DATA_WIDTH = 32,
    parameter ADDR_WIDTH = 8
)(
    input wire escritaMem,
    input wire leituraMem,
    input wire clk,
    input wire clk_50MHz,
    input wire reset,

    input wire [DATA_WIDTH-1:0] dado_escrita,
    input wire [31:0] endereco,

    output wire [DATA_WIDTH-1:0] dado_leitura
);

    localparam integer PROFUNDIDADE = (1 << ADDR_WIDTH);

    // Preserva a saturacao de enderecos da versao antiga.
    wire [ADDR_WIDTH-1:0] endereco_ram =
        (|endereco[31:ADDR_WIDTH])
            ? {ADDR_WIDTH{1'b1}}
            : endereco[ADDR_WIDTH-1:0];

    // Armazenamento destinado aos blocos M9K.
    (* ramstyle = "M9K" *)
    reg [DATA_WIDTH-1:0] mem [0:PROFUNDIDADE-1];

    reg [DATA_WIDTH-1:0] dado_ram_reg;

    // Bits usados para simular a limpeza da memoria.
    reg [PROFUNDIDADE-1:0] valido;
    reg valido_lido;

    // Escrita na borda de descida do clock da CPU.
    // Nao aplicar reset diretamente ao array mem.
    always @(negedge clk) begin
        if (reset && escritaMem)
            mem[endereco_ram] <= dado_escrita;
    end

    // Reset logico das palavras.
    always @(negedge clk or negedge reset) begin
        if (!reset)
            valido <= {PROFUNDIDADE{1'b0}};
        else if (escritaMem)
            valido[endereco_ram] <= 1'b1;
    end

    // Leitura registrada no clock de 50 MHz.
    always @(posedge clk_50MHz) begin
        dado_ram_reg <= mem[endereco_ram];
    end

    // A validade acompanha a leitura registrada.
    always @(posedge clk_50MHz or negedge reset) begin
        if (!reset)
            valido_lido <= 1'b0;
        else
            valido_lido <= valido[endereco_ram];
    end

    // Mantem a interface de leitura do processador.
    assign dado_leitura =
        (reset && leituraMem && valido_lido)
            ? dado_ram_reg
            : {DATA_WIDTH{1'b0}};

endmodule