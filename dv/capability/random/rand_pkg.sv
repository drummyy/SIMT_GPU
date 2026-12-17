// Capability probe: package for the constrained-random probe (rand_probe.sv).
package rand_pkg;

  localparam int ITER = 2000;

  class item;
    rand bit [7:0] lim;
    rand bit [7:0] arr[];
    rand bit [3:0] uq[4];
    rand bit [1:0] kind;
    rand bit [7:0] payload;
    rand bit flag;
    rand bit [7:0] dep;
    rand bit [7:0] fixed;
    randc bit [3:0] rc;
    int n_pre = 0;
    int n_post = 0;

    constraint lim_c {lim < 10;}
    constraint arr_c {
      arr.size() inside {[2 : 6]};
      foreach (arr[i]) {
        arr[i] inside {[10 : 20]};
        if (i > 0) arr[i] > arr[i-1];
      }
    }
    // unique {} is rejected by xsim (see the compile_fail case); the
    // pairwise form is equivalent.
    constraint uq_c {foreach (uq[i]) foreach (uq[j]) if (i < j) uq[i] != uq[j];}
    constraint kind_c {
      kind dist {
        0 := 1,
        [1 : 3] :/ 3
      };
    }
    // Implication: kind 0 forces a small payload.
    constraint impl_c {kind == 0 -> payload < 4;}
    // Without solve-before, flag = 1 would be picked with probability 1/257.
    constraint order_c {
      flag -> dep == 0;
      solve flag before dep;
    }

    function void pre_randomize();
      n_pre++;
    endfunction
    function void post_randomize();
      n_post++;
    endfunction
  endclass

  // dist with no other constraint on the variable.
  class dist_only;
    rand bit [1:0] kind;
    constraint kind_c {
      kind dist {
        0 := 1,
        [1 : 3] :/ 3
      };
    }
  endclass
endpackage
