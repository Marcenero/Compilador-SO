// Fase 6B.2: banco da CPU com acesso explicito para contexto.
// Mantem duas leituras assincronas e escrita normal no negedge.
// A restauracao tem prioridade sobre escritas normais/JAL.
module bancoDeRegistradores (
    input wire clk,
    input wire reset,
    input wire permite_escrita,
    input wire sinalNOP,
    input wire sinalJAL,
    input wire [5:0] endereco_leitura1,
    input wire [5:0] endereco_leitura2,
    input wire [5:0] endereco_escrita,
    input wire [31:0] dado_escrita,
    output wire [31:0] dado_lido1,
    output wire [31:0] dado_lido2,

    // Portas dedicadas ao salvamento/restauracao de contexto.
    input wire [5:0] indice_contexto,
    output wire [31:0] dado_contexto_lido,
    input wire habilita_restauracao_contexto,
    input wire [31:0] dado_contexto_restaurar
);
    localparam [5:0] RA = 6'd63;
    reg [31:0] registradores [0:63];
    integer i;

    // Nao depender do sinalNOP para ler o contexto.
    assign dado_contexto_lido = registradores[indice_contexto];
    assign dado_lido1 = sinalNOP ? 32'd0 : registradores[endereco_leitura1];
    assign dado_lido2 = sinalNOP ? 32'd0 : registradores[endereco_leitura2];

    always @(negedge clk or negedge reset) begin
        if (!reset) begin
            for (i = 0; i < 64; i = i + 1)
                registradores[i] <= 32'd0;
        end
        else if (habilita_restauracao_contexto) begin
            // Um registrador por borda negativa durante a restauracao.
            registradores[indice_contexto] <= dado_contexto_restaurar;
        end
        else begin
            if (permite_escrita)
                registradores[endereco_escrita] <= dado_escrita;
            if (sinalJAL)
                registradores[RA] <= dado_escrita;
        end
    end
endmodule