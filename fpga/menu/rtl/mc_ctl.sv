// MMC_Core (MiSTer MediaCenter Standalone): the control block in DDR.
//
// With the menu core the player sends its picture settings to the Main
// (fb_cmd3 in /dev/MiSTer_cmd), and the Main passes them to the core (status
// bits, LFB_* registers). MMC_Core runs on the official Main, so the player
// writes them into a block of DDR instead, and this module reads it every
// POLL clocks (about 0.6 ms at 108 MHz) and writes back what the core has to
// tell: controller, keyboard, the 15 kHz mode it really produces.
//
// The block, at BASE (0x23D00000), 32-bit little-endian words:
//
//   from the player (read by the core)
//    0  magic 0x4D4D4331 ("MMC1"): anything else turns the picture off
//    1  sequence number, copied into word 17 once read
//    2  flags: [0] on (the player's pages are shown)  [1] fields (interlaced
//       picture)  [2] wide  [3] pillar  [4] crop  [5] vfilter
//       [8:6] CRT mode (0 auto, 1 576i, 2 288p, 3 480i, 4 240p)
//       [9] PAL when not set by the picture (the menu_pal default)
//       [25:16] ratio (1/1024 of the height, of the width with pillar)
//    3  [5:0] frame buffer format (as the scaler's: [2:0] 110 32 bits,
//       100 16 bits; [4] BGR; [5] YUV 4:2:2)
//    4  physical address of the page shown (a page flip is a write here)
//    5  [11:0] width  [27:16] height
//    6  [13:0] stride in bytes
//    7  [11:0] aspect x  [27:16] aspect y (HDMI shape; 0 = the whole screen)
//    8  CRT Adjust: [4:0] h size  [13:8] h position  [20:16] v size
//       [28:24] v position (two's complement, as fb_cmd3 crt)
//    9-11  0
//   12  Home menu values from the player: status[31:0] (bit 0 sent as 0)
//   13  status[63:32]
//   14  push counter: a change makes the core hand words 12-13 to the Main
//       (hps_io status_in / status_set), so the menu shows the player's values
//   15  0
//
//   from the core (written by the core)
//   16  magic 0x4D4D4343 ("MMCC")
//   17  the last sequence number read from word 1
//   18  joystick 0 (hps_io joystick_0: [3:0] right, left, down, up, then the
//       buttons named in CONF_STR: A, B, X, Y, L, R, Select, Start, ZL, ZR)
//   19  [10:0] ps2_key (bit 10 toggles at every key event, bit 9 pressed,
//       [8:0] scan code with bit 8 = extended)
//   20  [0] PAL  [1] interlaced  [2] scaled  [3] scandoubler (31 kHz)
//       [4] toggles at each Home menu "Reset CRT adjust"
//   21  polls done (a counter)
//   22  Home menu values: status[31:0]
//   23  status[63:32]
//   24-27  bus counters for diagnosis (dbg, from mmc_core.sv): 24 cycles
//       mc_zc wanted the bus, 25 mc_zc transfers, 26 cycles mc_acc wanted
//       the bus, 27 [23:0] mc_acc transfers [30:24] core resets [31] FB (on)
//   28-31  longest wait for words, 108 MHz clocks (dbg): 28 mc_zc, 29 mc_acc,
//       30 mc_out, 31 mc_ctl
module mc_ctl #(parameter [31:0] BASE = 32'h23D00000, parameter POLL = 16)
(
	input             clk,

	output reg [28:0] ddr_addr,
	output reg  [7:0] ddr_burst,
	output reg        ddr_rd = 0,
	output reg        ddr_we = 0,
	output     [63:0] ddr_din,
	input             ddr_busy,
	input      [63:0] ddr_dout,
	input             ddr_dout_ready, // only for this block's reads
	input             grant,
	output            want,
	output            idle,

	// to the player
	input      [31:0] joy,
	input      [10:0] ps2_key,
	input       [3:0] mode,
	input             osd,
	input      [63:0] status,
	input     [255:0] dbg,      // words 24-31

	// to the Main (Home menu values)
	output reg [63:0] st_in = 0,
	output reg [31:0] st_cnt = 0,

	// from the player
	output reg        on = 0,
	output reg        fields = 0,
	output reg        wide = 0,
	output reg        pillar = 0,
	output reg        crop = 0,
	output reg        vfilter = 0,
	output reg  [2:0] crt_mode = 0,
	output reg        menu_pal = 0,
	output reg  [9:0] ratio = 0,
	output reg  [5:0] fmt = 0,
	output reg [31:0] base = 0,
	output reg [11:0] width = 0,
	output reg [11:0] height = 0,
	output reg [13:0] stride = 0,
	output reg [11:0] arx = 0,
	output reg [11:0] ary = 0,
	output reg signed [4:0] adj_hsize = 0,
	output reg signed [5:0] adj_hpos = 0,
	output reg signed [4:0] adj_vsize = 0,
	output reg signed [4:0] adj_vpos = 0
);

localparam [31:0] MAGIC_IN  = 32'h4D4D4331;
localparam [31:0] MAGIC_OUT = 32'h4D4D4343;

localparam S_WAIT = 0, S_RD = 1, S_RECV = 2, S_USE = 3, S_WR = 4, S_SEND = 5;
reg  [2:0] state = S_WAIT;

reg [POLL-1:0] poll = 0;
reg [31:0] polls = 0;
reg [31:0] w[16];      // words 0-15 as read
reg  [3:0] rx = 0;     // 64-bit words received
reg  [3:0] tx = 0;     // 64-bit words sent
reg [31:0] seq = 0;

// the answer, word pair tx (words 16+2tx, 17+2tx)
reg [31:0] lo, hi;
always @(*) begin
	lo = 0;
	hi = 0;
	case(tx)
		0: begin lo = MAGIC_OUT; hi = seq; end
		1: begin lo = joy; hi = {21'd0, ps2_key}; end
		2: begin lo = {27'd0, osd, mode}; hi = polls; end
		3: begin lo = status[31:0]; hi = status[63:32]; end
		4: begin lo = dbg[31:0];    hi = dbg[63:32];    end
		5: begin lo = dbg[95:64];   hi = dbg[127:96];   end
		6: begin lo = dbg[159:128]; hi = dbg[191:160]; end
		7: begin lo = dbg[223:192]; hi = dbg[255:224]; end
		default: ;
	endcase
end
assign ddr_din = {hi, lo};

assign want = (state == S_RD || state == S_WR) && !ddr_rd && !ddr_we;
assign idle = !ddr_rd && !ddr_we && (state == S_WAIT || state == S_USE);

always @(posedge clk) begin
	if(ddr_rd && !ddr_busy) ddr_rd <= 0;

	case(state)
		S_WAIT: begin
				poll <= poll + 1'd1;
				if(&poll) state <= S_RD;
			end

		S_RD: if(grant && !ddr_rd && !ddr_we) begin
				ddr_addr  <= BASE[31:3];
				ddr_burst <= 8'd8;          // words 0-15
				ddr_rd    <= 1;
				rx        <= 0;
				state     <= S_RECV;
			end

		S_RECV: if(ddr_dout_ready) begin
				w[{rx[2:0], 1'b0}] <= ddr_dout[31:0];
				w[{rx[2:0], 1'b1}] <= ddr_dout[63:32];
				rx <= rx + 1'd1;
				if(rx == 7) state <= S_USE;
			end

		S_USE: begin
				on <= 0;
				if(w[0] == MAGIC_IN) begin
					seq       <= w[1];
					on        <= w[2][0];
					fields    <= w[2][1];
					wide      <= w[2][2];
					pillar    <= w[2][3];
					crop      <= w[2][4];
					vfilter   <= w[2][5];
					crt_mode  <= w[2][8:6];
					menu_pal  <= w[2][9];
					ratio     <= w[2][25:16];
					fmt       <= w[3][5:0];
					base      <= w[4];
					width     <= w[5][11:0];
					height    <= w[5][27:16];
					stride    <= w[6][13:0];
					arx       <= w[7][11:0];
					ary       <= w[7][27:16];
					adj_hsize <= w[8][4:0];
					adj_hpos  <= w[8][13:8];
					adj_vsize <= w[8][20:16];
					adj_vpos  <= w[8][28:24];
					st_in     <= {w[13], w[12]};
					st_cnt    <= w[14];
				end
				polls <= polls + 1'd1;
				state <= S_WR;
			end

		S_WR: if(grant && !ddr_rd && !ddr_we) begin
				ddr_addr  <= BASE[31:3] + 29'd8; // word 16
				ddr_burst <= 8'd8;               // words 16-31
				ddr_we    <= 1;
				tx        <= 0;
				state     <= S_SEND;
			end

		S_SEND: if(ddr_we && !ddr_busy) begin
				tx <= tx + 1'd1;
				if(tx == 7) begin
					ddr_we <= 0;
					state  <= S_WAIT;
				end
			end
	endcase
end

endmodule
