# Mentor week pack — Chapter 7, complexity, memory manager

This file bundles three artifacts you asked for: a concise **technical guide** for a custom memory manager, a **stack vs heap** reference (print-friendly layout), and a **quiz** with answers. Use it alongside your book and your mentor’s feedback.

---

## 0. Align “Chapter 7” with *your* book

Your folder contains a PDF whose metadata matches **ISBN 978-1-58450-452-8**, which is usually **“C++ for Game Programmers”, second edition** (Charles River Media / Cengage, **Michael Dickheiser**, building on Noel Llopis’s first edition). Chapter order **differs** between editions.

**Action:** open the **table of contents** in your PDF and note the **exact title of Chapter 7**. Read that chapter with the questions in §0.1 regardless of the topic name.

### 0.1 Questions to ask while reading Chapter 7

- What **resources** are acquired, and where are they **released** (destructors, `close`, `free`, etc.)?
- What are the **costs** the author warns about (virtual calls, copies, exceptions, indirection)?
- What would break if this code ran in a **tight loop** or on a **memory budget**?
- How does this chapter connect to **ownership** and to **custom allocation** later?

---

## 1. Technical guide — custom memory manager (game / systems style)

### 1.1 Learning goals (what “done” looks like)

You can explain and demonstrate:

- **Why** `malloc` / `operator new` can be a bad fit for hot paths (latency spikes, fragmentation, bookkeeping overhead).
- **Three allocator families:** bump/arena, fixed-size **pool**, and a thin **wrapper** around the system allocator with **statistics**.
- **Alignment:** why `alignas` / over-allocation + pointer adjustment matter for SIMD, GPU upload paths, and hardware rules.
- **Fragmentation:** external vs internal; how pools and arenas reduce **external** fragmentation for fixed lifetimes.

### 1.2 Recommended build order (incremental)

1. **Stats-only layer**  
   Intercept allocations (see §1.5) or wrap `malloc`/`free` in your own `allocate` / `deallocate` that increments **count**, **total bytes**, **peak bytes**, optional **histogram** of sizes.

2. **Linear allocator (bump / arena)**  
   One big block, `offset` pointer, `reset()` for **frame** or **level** lifetime. No individual `free` (or only “free all”). Best teaching ROI: you feel **cache locality** and **predictable cost**.

3. **Fixed-size pool**  
   Array of fixed slots + free list (intrusive linked list inside unused slots). `allocate` / `free` are **O(1)** and **low variance**—good for particles, events, small components.

4. **Alignment helper**  
   `aligned_alloc` (C11) or manual round-up: `aligned_ptr = (void*)((uintptr_t)p + mask) & ~mask`.

5. **Optional:** small segregated freelists by size class (more work; only after pool works).

### 1.3 API sketch (keep it boring and clear)

```cpp
// Example only — names are up to you
struct AllocationStats {
    std::uint64_t alloc_count{};
    std::uint64_t free_count{};
    std::uint64_t current_bytes{};
    std::uint64_t peak_bytes{};
};

class ArenaAllocator {
public:
    explicit ArenaAllocator(std::size_t capacity_bytes);
    void* allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t));
    void reset(); // frees logical lifetime, not OS memory
    [[nodiscard]] const AllocationStats& stats() const noexcept { return stats_; }
private:
    // backing storage, cursor, stats_
};
```

### 1.4 Tests and benchmarks you can show your mentor

- **Correctness:** repeated alloc/reset; pool alloc/free patterns; **double-free** detection in debug; guard canaries around blocks (debug only).
- **Stress:** N allocations of random sizes (arena vs system) — compare **max latency** and **total time**, not only averages.
- **Fragmentation story:** explain in prose with a **diagram** of holes (even if you cannot measure OS heap directly, you can show **pool eliminates holes** for fixed sizes).

### 1.5 Overriding global `operator new` (read before you ship)

- **Pros:** global visibility, leak tracking, guard bytes.
- **Cons:** easy to **recurse** if your `new` calls something that calls `new`; must **bootstrap** with a raw system allocator for tracking metadata; interacts badly with **third-party libs** if not careful.

For a learning project, prefer: **explicit allocator objects** passed into subsystems, or a **macro** / `TaggedPointer` pattern, unless your mentor explicitly asked for global hooks.

### 1.6 “WebGPU-shaped” analogy (one sentence for your notes)

GPU work cares about **buffer lifetimes**, **explicit free or reuse**, and **batching**—same discipline as CPU-side arenas and pools: **who owns memory, for how long, and under what budget**.

---

## 2. Stack vs heap — quick reference “infographic” (text)

```
┌──────────────────────────────────────────────────────────────────────────────┐
│                         STACK vs HEAP (conceptual)                            │
├───────────────────────────────┬──────────────────────────────────────────────┤
│ STACK (automatic storage)     │ HEAP (dynamic storage)                        │
├───────────────────────────────┼──────────────────────────────────────────────┤
│ Lifetime tied to scope /      │ Lifetime YOU control (until free/delete)     │
│   function call               │                                              │
├───────────────────────────────┼──────────────────────────────────────────────┤
│ Size often fixed at compile   │ Size can depend on runtime data              │
│   time for arrays (care: VLA) │                                              │
├───────────────────────────────┼──────────────────────────────────────────────┤
│ Very fast: pointer bump       │ Slower: allocator bookkeeping, possible      │
│                               │   contention, fragmentation, cache misses  │
├───────────────────────────────┼──────────────────────────────────────────────┤
│ Limited capacity; deep        │ Large; misuse → leaks, use-after-free,       │
│   recursion → overflow risk   │   fragmentation, non-deterministic latency     │
├───────────────────────────────┼──────────────────────────────────────────────┤
│ Great for: small locals,      │ Great for: large buffers, variable counts,   │
│   value semantics, POD batches│   data outliving the call frame              │
└───────────────────────────────┴──────────────────────────────────────────────┘
```

**Game angle:** hot paths favor **stack / linear bump / pools**; avoid scattering tiny heap allocs inside inner loops.

---

## 3. Quiz — complexity & memory (with answers)

### Questions

**Q1.** True or false: \(O(n^2)\) is always slower than \(O(n \log n)\) for every \(n\).

**Q2.** You double the input size \(n\) for an \(O(n^2)\) algorithm. Roughly what happens to runtime if constants stay similar?

**Q3.** What is **amortized** \(O(1)\) vs **worst-case** \(O(1)\)? Name one STL structure where amortized matters.

**Q4.** Why can a **linked list** be worse than a **dynamic array** for traversal on modern CPUs, even if Big-O is the same?

**Q5.** What is **external fragmentation**?

**Q6.** Why does a **fixed-size pool** reduce allocator stress for many same-sized objects?

**Q7.** Your frame budget is 16.7 ms. Your memory manager occasionally spikes to 2 ms on `allocate`. Is “average allocation time 0.01 ms” enough to ignore the spike?

**Q8.** Space complexity: if you copy an entire \(n\)-element array into a new array each iteration of a loop running \(n\) times, what is a tight Big-O for the **extra** memory pattern (ignoring low-level constants)?

---

### Answers

**A1.** **False.** Big-O hides constants and small-\(n\) behavior; for tiny \(n\), a simple \(O(n^2)\) loop can beat a heavy \(O(n \log n)\) setup.

**A2.** It tends to scale by about **\(4\times\)** (because \((2n)^2 = 4n^2\)).

**A3.** **Amortized** averages cost over a sequence of operations (some ops pay for future cheap ops). **Worst-case** bounds every single op. Example: **`std::vector::push_back`** is amortized constant time for appends because occasional reallocations pay forward.

**A4.** **Cache locality:** arrays traverse contiguous memory; linked lists jump through pointers, causing more **cache misses** and limiting prefetch.

**A5.** **External fragmentation:** free memory exists as **many small holes**, so a **large contiguous** request fails even if **total** free space is enough.

**A6.** Same slot size → **no size-class search**, simple free list, predictable reuse, fewer metadata paths → **lower variance** and less fragmentation **for that size**.

**A7.** **No.** Real-time-ish code cares about **tail latency** / worst spikes; a rare 2 ms can matter depending on what else shares the budget.

**A8.** If each iteration allocates a fresh length-\(n\) buffer and you keep all versions alive, peak extra memory can be **\(O(n^2)\)**. If you reuse one buffer of size \(n\), extra is typically **\(O(n)\)**. (Always state what stays alive.)

---

## 4. Suggested agenda before your next mentor session

| Day | Task |
|-----|------|
| 1 | Read TOC + Chapter 7; write 10 bullet “what I learned + cost” notes |
| 2 | Complexity: work 5 small problems (nested loops, binary search, hash map lookups) and label time/space |
| 3 | Implement stats + arena + one benchmark table |
| 4 | Implement fixed pool + alignment helper + tests |
| 5 | 1-page write-up: tradeoffs, benchmark, **one question** for your mentor |

---

*End of pack.*
