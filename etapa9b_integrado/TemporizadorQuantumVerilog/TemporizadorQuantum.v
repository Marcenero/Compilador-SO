// Fase 6A.1 - Temporizador por instrucoes concluidas.
// Este modulo nao altera o PC nem executa o tratador de interrupcao.
module TemporizadorQuantum #(
    parameter integer QUANTUM = 32
)(
    input wire clk,
    input wire reset_n,
    input wire modo_usuario,
    input wire instrucao_concluida,
    input wire reconhecer_interrupcao,
    input wire permitir_quantum,
    input wire limpar_quantum,
    output reg interrupcao_pendente,
    output wire [31:0] contador_instrucoes
);

    localparam integer LARGURA_CONTADOR =
        (QUANTUM <= 1) ? 1 : $clog2(QUANTUM);

    reg [LARGURA_CONTADOR-1:0] contador;

    // Estende a contagem com zeros para facilitar a observacao no ModelSim.
    assign contador_instrucoes = contador;

    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            contador <= {LARGURA_CONTADOR{1'b0}};
            interrupcao_pendente <= 1'b0;
        end
        else if (reconhecer_interrupcao || limpar_quantum || !permitir_quantum) begin
            // Prioridade sobre uma conclusao de instrucao no mesmo ciclo.
            contador <= {LARGURA_CONTADOR{1'b0}};
            interrupcao_pendente <= 1'b0;
        end
        else if (modo_usuario && instrucao_concluida && permitir_quantum &&
                 !interrupcao_pendente) begin
            if (contador == (QUANTUM - 1)) begin
                contador <= {LARGURA_CONTADOR{1'b0}};
                interrupcao_pendente <= 1'b1;
            end
            else begin
                contador <= contador + 1'b1;
            end
        end
        // No modo kernel, em stall, ou com IRQ pendente: mantem estado.
    end

endmodule
