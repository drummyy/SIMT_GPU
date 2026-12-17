// Capability probe: language features a class-based testbench relies on:
// packages, parameterized modules/classes/interfaces, interfaces with
// modports and clocking blocks, virtual interfaces in classes, queues,
// associative and dynamic arrays and their methods, mailbox, semaphore,
// events, fork/join variants, process control, polymorphism, static
// members, enums, packed structs and unions, streaming operators, strings,
// interface classes, inside.
//
// Every check is computed from an input offset k: 0 in variant pass, 1 in
// variant perturb. The expected values are those for k = 0, so in perturb
// every check (N_CHECKS) must fail: no check is blind to its input.
// Variant waitfork_kill records a gap: wait fork after disable fork hangs.
// Variant widen64 records a gap: some 1-bit results used in a 64-bit
// context get garbage upper bits.
// Parameterized interface with a modport and a clocking block.
interface lang_if #(
    parameter int W = 8
) (
    input logic clk
);
  logic         inc;
  logic [W-1:0] count;

  clocking cb @(posedge clk);
    default input #1step output #1;
    output inc;
    input count;
  endclocking

  modport dut(input clk, inc, output count);
endinterface

// Counter DUT on a modport; width from the interface parameter.
module lang_counter #(
    parameter int W = 8
) (
    lang_if.dut bus
);
  initial bus.count = '0;
  always_ff @(posedge bus.clk) if (bus.inc) bus.count <= bus.count + 1'b1;
endmodule

// Parameterized module.
module lang_inv #(
    parameter int W = 8
) (
    input  logic [W-1:0] a,
    output logic [W-1:0] y
);
  assign y = ~a;
endmodule

module lang_probe;
  import cap_pkg::*;
  import lang_pkg::*;

  // Class holding a virtual (parameterized) interface.
  class pulser;
    virtual lang_if #(16) vif;
    function new(virtual lang_if #(16) v);
      vif = v;
    endfunction
    task pulse(int n);
      repeat (n) begin
        @(vif.cb);
        vif.cb.inc <= 1'b1;
        @(vif.cb);
        vif.cb.inc <= 1'b0;
      end
      @(vif.cb);
      @(vif.cb);
    endtask
  endclass

  logic clk = 0;
  always #5 clk = ~clk;

  lang_if #(16) bus (.clk(clk));
  lang_counter #(16) u_cnt (.bus(bus.dut));

  logic [11:0] inv_a;
  logic [11:0] inv_y;
  lang_inv #(
      .W(12)
  ) u_inv (
      .a(inv_a),
      .y(inv_y)
  );

  int k;

  // Watchdog for variant waitfork_kill, so a hang is reported in-band.
  initial begin
    if (variant() == "waitfork_kill") begin
      #10000;
      $display("CAP_WAITFORK_HANG wait fork still blocked at %0d", $time);
      $finish;
    end
  end

  initial begin
    string v;
    pulser p;
    box #(
        .T(byte),
        .N(3)
    ) bx;
    shape sh;
    rect rc;
    square sq;
    has_id hid;
    tagged_item ti;
    int q[$];
    int aa[string];
    int da[];
    int idx[$];
    int mx[$];
    string key;
    int n;
    mailbox #(int) mb;
    semaphore sem;
    event ev;
    process pr;
    nib_u_t u;
    state_e st;
    bit [15:0] w16;
    byte bytes[];
    string s;
    time t0;
    bit ok;

    v = variant();
    k = (v == "perturb") ? 1 : 0;
    $display("CAP_INFO probe=lang variant=%s k=%0d", v, k);

    // Gap: unguarded disable fork, then wait fork on a new child.
    if (v == "waitfork_kill") begin
      fork
        #5;
        #20;
      join_any
      disable fork;
      fork
        #4;
      join_none
      wait fork;
      $display("CAP_WAITFORK returned");
    end
    bus.inc = 0;

    // Package function and parameter.
    check_int("pkg_function", 4, add_base(1 + k));

    // Parameterized module (W = 12).
    inv_a = 12'h0f0 + 12'(k);
    #1;
    check_int("param_module", 12'hf0f, inv_y);

    // Parameterized class with a type parameter.
    bx = new();
    bx.fill(byte'(1 + k));
    check_int("param_class", 1 + 2 + 3, bx.total());

    // Interface, modport, clocking block, virtual interface in a class.
    p = new(bus);
    p.pulse(5 + k);
    check_int("vif_clocking_count", 5, bus.count);

    // Queue.
    q = '{1, 2, 3};
    q.push_front(0);
    q.push_back(4 + k);
    q.insert(2, 9);
    q.delete(2);
    check_int("queue_sum", 10, q.sum());
    check_int("queue_pop_back", 4, q.pop_back());

    // Associative array and its iteration methods.
    aa["b"] = 2;
    aa["a"] = 1;
    aa["c"] = 3 + k;
    if (k) aa["d"] = 0;
    n = 0;
    if (aa.first(key)) do n = n * 10 + aa[key]; while (aa.next(key));
    check_int("assoc_ordered_walk", 123, n);
    check_int("assoc_exists_num", 30, aa.num() * 10 + (aa.exists("d") ? 1 : 0));

    // Dynamic array methods.
    da = new[5];
    foreach (da[i]) da[i] = (i * 7) % 5 + k;
    da.sort();
    idx = da.find_index with (item > 2);
    check_int("dynarray_sort_find", 2, idx.size());
    mx = da.max();
    check_int("dynarray_max", 4, mx[0]);

    // Mailbox (bounded) with producer and consumer.
    mb = new(2);
    n  = 0;
    fork
      for (int i = 1; i <= 4; i++) mb.put(i + k);
      repeat (4) begin
        int x;
        mb.get(x);
        n += x;
      end
    join
    check_int("mailbox_sum", 10, n);

    // Semaphore.
    sem = new(1 + k);
    n   = 0;
    fork
      begin
        sem.get(1);
        #10;
        n = n + 1;
        sem.put(1);
      end
      begin
        #1;
        sem.get(1);
        n = n * 10 + 2;
        sem.put(1);
      end
    join
    check_int("semaphore_order", 12, n);

    // Events and wait(ev.triggered).
    t0 = $time;
    fork
      wait (ev.triggered);
      begin
        #(3 + k);
        ->ev;
      end
    join
    check_int("event_wait", 3, $time - t0);

    // fork/join_any + disable fork, inside a guard fork...join: in xsim an
    // unguarded disable fork makes every later wait fork in the same
    // process hang (variant waitfork_kill).
    n = 0;
    fork
      begin
        fork
          begin
            #5;
            n = 1;
          end
          begin
            #(20 - 18 * k);
            n = 2;
          end
        join_any
        disable fork;
      end
    join
    #30;
    check_int("join_any_disable_fork", 1, n);
    t0 = $time;
    fork
      #4;
      #(6 + k);
    join_none
    wait fork;
    check_int("join_none_wait_fork", 6, $time - t0);

    // Process control.
    fork
      begin
        pr = process::self();
        #100;
        n = 99;
      end
    join_none
    #1;
    if (k == 0) pr.kill();
    #200;
    check_int("process_kill", 1, pr.status() == process::KILLED);

    // Polymorphism, $cast, static members.
    sq = new(3 + k);
    if (k) rc = new(1, 1);
    sh = sq;
    check_int("virtual_dispatch", 9, sh.area());
    // Boolean results go through a bit variable: used directly as a 64-bit
    // value they can carry garbage upper bits in xsim (variant widen64).
    ok = $cast(rc, sh) && rc.w == 3;
    check_int("cast_down", 1, ok);
    check_int("static_member", 1, shape::n_made);

    // Interface class.
    ti  = new(4 + k);
    hid = ti;
    check_int("interface_class", 40, hid.id());

    // Enum methods.
    st = IDLE;
    repeat (1 + k) st = st.next();
    check_str("enum_name_next", "RUN", st.name());

    // Packed struct and union.
    u.b = 8'h5a + 8'(k);
    check_int("packed_union_struct", 8'h5a, {u.n.hi, u.n.lo});

    // Streaming operators.
    w16   = 16'h1234 + 16'(k);
    bytes = {>>byte{w16}};
    check_int("stream_pack", 8'h12 * 256 + 8'h34, {bytes[0], bytes[1]});
    w16 = {<<8{w16}};
    check_int("stream_reverse", 16'h3412, w16);

    // Strings.
    s = $sformatf("%s-%0d", "abc", 7 + k);
    check_str("string_sformatf_toupper", "ABC-7", s.toupper());
    check_int("string_atoi_substr", 7, s.substr(4, 4).atoi());

    // inside with ranges and sets.
    ok = (5 + k) inside {[1 : 3], 5, [8 : 9]};
    check_int("inside", 1, ok);

    // Gap: the same expressions passed straight to check_int's longint
    // argument (IEEE 1800-2017 11.8: a 1-bit result zero-extends).
    if (v == "widen64") begin
      check_int("inside_as_longint", 1, (5 + k) inside {[1 : 3], 5, [8 : 9]});
      check_int("cast_and_as_longint", 1, $cast(rc, sh) && rc.w == 3);
    end

    done();
    $finish;
  end
endmodule
