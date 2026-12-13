// MMC_Core: mc_bus (see mc_bus.sv) with a fourth master, mc_ctl (the control
// block, a few words every 0.6 ms). mc_ctl goes first whenever mc_out has
// nothing to fetch; then mc_zc and mc_acc as in mc_bus. The menu core keeps
// mc_bus.sv as it is.
module mc_bus4 #(parameter ZT = 16, parameter AT = 256)
(
	input         clk,
	input         own,       // the bus is the frame buffer's

	input  [28:0] m_addr,
	input   [7:0] m_burst,
	input         m_rd,
	input         m_idle,
	output        m_grant,
	output        m_ready,

	input  [28:0] c_addr,
	input   [7:0] c_burst,
	input         c_rd,
	input         c_we,
	input  [63:0] c_din,
	input         c_want,
	input         c_idle,
	output        c_grant,
	output        c_ready,

	input  [28:0] z_addr,
	input   [7:0] z_burst,
	input         z_rd,
	input         z_we,
	input  [63:0] z_din,
	input         z_want,
	input         z_idle,
	output        z_grant,
	output        z_ready,

	input  [28:0] a_addr,
	input   [7:0] a_burst,
	input         a_rd,
	input         a_we,
	input  [63:0] a_din,
	input         a_want,
	input         a_idle,
	output        a_grant,
	output        a_ready,

	input         busy,
	input         ready,
	output [28:0] addr,
	output  [7:0] burst,
	output        rd,
	output        we,
	output [63:0] din,
	output        idle,
	output  [1:0] who        // whose transfers and words these are: 0 m, 1 c, 2 z, 3 a
);

reg       csel = 0, zsel = 0, asel = 0;
reg       last_a = 0;          // the last turn was mc_acc's
reg [8:0] turns = 0;           // transfers in this turn

wire z_full = turns >= ZT && a_want;
wire a_full = turns >= AT && z_want;

always @(posedge clk) begin
	if (!csel && !zsel && !asel) begin
		turns <= 0;
		if (own && m_idle) begin
			if (c_want) csel <= 1;
			else if (z_want && (!a_want || last_a)) zsel <= 1;
			else if (a_want) asel <= 1;
		end
	end
	else if (csel) begin
		if (c_idle && !c_want) csel <= 0;
	end
	else if (zsel) begin
		if ((z_rd || z_we) && !busy) turns <= turns + 1'd1;
		if (z_idle && (!m_idle || !z_want || !own || z_full || c_want)) begin
			zsel   <= 0;
			last_a <= 0;
		end
	end
	else begin
		if ((a_rd || a_we) && !busy) turns <= turns + 1'd1;
		if (a_idle && (!m_idle || !a_want || !own || a_full || c_want)) begin
			asel   <= 0;
			last_a <= 1;
		end
	end
end

assign m_grant = own & ~csel & ~zsel & ~asel;
assign c_grant = own & csel;
assign z_grant = own & zsel & m_idle & ~z_full;
assign a_grant = own & asel & m_idle & ~a_full;
assign m_ready = ready & ~csel & ~zsel & ~asel;
assign c_ready = ready & csel;
assign z_ready = ready & zsel;
assign a_ready = ready & asel;
assign addr    = csel ? c_addr  : zsel ? z_addr  : asel ? a_addr  : m_addr;
assign burst   = csel ? c_burst : zsel ? z_burst : asel ? a_burst : m_burst;
assign rd      = csel ? c_rd    : zsel ? z_rd    : asel ? a_rd    : m_rd;
assign we      = (csel & c_we) | (zsel & z_we) | (asel & a_we);
assign din     = csel ? c_din : asel ? a_din : z_din;
assign idle    = m_idle & ~csel & ~zsel & ~asel;
assign who     = csel ? 2'd1 : zsel ? 2'd2 : asel ? 2'd3 : 2'd0;

endmodule
