; Run with z3 FrameMapping.smt2. Each query seeks a counterexample and must be unsat.
; Mathematical integers are deliberate. Check machine bounds separately before narrowing.
(set-logic QF_NIA)
(define-fun hi () Int 9223372036854775807)
(define-fun lo () Int (- (- hi) 1))
(define-fun signed ((n Int)) Bool (<= lo n hi))
(declare-const x Int)
(declare-const y Int)
(declare-const z Int)
(declare-const f Int)

; Nonempty adjacent closed segments. The predecessor ends before the lower_bound
; query and the selected end reaches it. A virtual predecessor -1 covers frame 0.
(push)
(assert (and (<= (- 1) x) (= y (+ x 1)) (<= y z) (< x f) (<= f z)))
(assert (not (and (<= y f z) (< x z))))
(check-sat)
(pop)

; For strictly increasing anchors, x and y bound the consumed target prefix.
; An arbitrary consumed anchor ends at or before x, a future one at or after y.
; Crossing either neighbor itself is sufficient for rejection.
(push)
(assert (and (< x y) (<= x f) (< f y)))
(assert (or (and (<= z x) (< f z)) (and (>= z y) (>= f z))))
(check-sat)
(pop)

; Timestamp offset gate, with the exclusive source count y.
(push)
(assert (and (<= 0 x) (< x hi) (<= 1 y hi) (signed z)))
(assert (not (and (signed (- x)) (signed (- y x))
                  (= (and (>= z (- x)) (< z (- y x)))
                     (and (<= 0 (+ x z)) (< (+ x z) y))))))
(check-sat)
(pop)

; Last two VFR times x < y, query f. The subtraction is short-circuited.
(push)
(assert (and (<= 0 x) (< x y) (<= y hi) (signed f)))
(assert (not (and (signed (- y x)) (=> (>= f y) (signed (- f y)))
                  (= (and (>= f y) (>= (- f y) (- y x))) (>= f (+ y (- y x)))))))
(check-sat)
(pop)

; Nearest, ties up, by residue comparison in both anchor and packet rounding.
(push)
(assert (and (<= 1 y hi) (<= 0 x) (< x y)))
(assert (not (and (signed (- y x)) (= (>= x (- y x)) (>= (* 2 x) y)))))
(check-sat)
(pop)

; Shift = key - start. The guard itself must also be defined.
(push)
(assert (and (signed x) (signed y)))
(assert (not (and (=> (> y 0) (signed (+ lo y))) (=> (< y 0) (signed (+ hi y)))
                  (= (or (and (> y 0) (< x (+ lo y))) (and (< y 0) (> x (+ hi y))))
                     (not (signed (- x y)))))))
(check-sat)
(pop)

; Wide product fallback. Each accumulation adds two residues and carries at
; most once. It preserves q*d+r, so doubling then optionally adding the
; fraction implements the next binary digit. Initially prefix = q = r = 0.
(push)
(assert (and (<= 1 z hi) (<= 0 x) (< x z) (<= 0 y) (< y z)))
(define-fun sum () Int (+ x y))
(define-fun carry () Int (ite (>= sum z) 1 0))
(define-fun residue () Int (- sum (* carry z)))
(assert (not (and (< sum 18446744073709551616) (<= 0 residue) (< residue z)
                  (= (+ (* carry z) residue) sum))))
(check-sat)
(pop)

; For any processed prefix x and fraction y/d, floor(x*y/d) fits
; signed int64. Intermediate quotients are monotone within the digit.
(push)
(assert (and (<= 0 x hi) (<= 0 y) (< y z) (<= z hi) (>= f 0) (<= (* f z) (* x y))))
(assert (> f x))
(check-sat)
(pop)

; One iteration of multiplyAndDivide. The prefix invariant is
; p*fraction = q*d + r. Each add reduces its residue by at most one modulus.
(declare-const prefix Int)
(declare-const digit Int)
(declare-const q Int)
(declare-const r Int)
(declare-const d Int)
(declare-const fraction Int)
(push)
(assert (and (<= 0 prefix) (<= 0 q) (<= 0 r) (< r d) (<= 0 fraction) (< fraction d)
             (or (= digit 0) (= digit 1)) (= (* prefix fraction) (+ (* q d) r))))
(define-fun twice () Int (* 2 r))
(define-fun c1 () Int (ite (>= twice d) 1 0))
(define-fun partial () Int (+ (- twice (* c1 d)) (* digit fraction)))
(define-fun c2 () Int (ite (>= partial d) 1 0))
(define-fun nextQ () Int (+ (* 2 q) c1 c2))
(define-fun nextR () Int (- partial (* c2 d)))
(assert (not (and (<= 0 nextR) (< nextR d)
                  (= (* (+ (* 2 prefix) digit) fraction) (+ (* nextQ d) nextR)))))
(check-sat)
(pop)

; Exact microseconds can be computed by scaling the quotient and residue
; separately. x is the frame number times the rate denominator.
(push)
(assert (and (> d 0) (= x (+ (* q d) r)) (<= 0 r) (< r d)
             (= (* r 1000000) (+ (* y d) z)) (<= 0 z) (< z d)))
(assert (not (= (* x 1000000) (+ (* (+ (* q 1000000) y) d) z))))
(check-sat)
(pop)
