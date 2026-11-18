//! Why a game function is stubbed rather than copied (#394). Every entry of the tables'
//! stubs takes one where it is declared, so that a stub stands next to its reason. A
//! stub of a hand-written function keeps its tests from running that function in the
//! tests of its callers: what it does there is its own tests' alone, and the reason
//! says why that is enough. The report lists, by group, the hand-written functions
//! stubbed in its tests with their reasons (README.md, "Stubs, callbacks and the call
//! log").

/// Each says what qualifies and what the stub must still do for the comparison to
/// stay honest. Every stub logs its calls with their arguments (and `this`), so a
/// caller that calls it otherwise fails whatever the reason.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum Why {
    /// It changes game state that the test's world does not hold: other objects, the
    /// game's lists, the map, players and cities. Its own tests check what it changes;
    /// the caller's check that it is called, with what, and what the caller does with
    /// its result. Only where the caller does not read back what it changes, or the
    /// stub writes that too (unit_set_state's orders): a stub that leaves out what its
    /// caller reads hides that caller's use of it. A function that draws from a generator
    /// that the rules read (the game's random numbers, rand) is one too, and its stub makes
    /// the draws a test's later draws would see (draws.rs).
    World,
    /// It only reads, and its result is the test's input: the stub answers from the
    /// queue within what the function can return (answers.rs), and the test checks the
    /// caller on each answer. Outputs it writes through pointers the stub writes too, and
    /// the draws it makes from the game's random numbers or the C runtime's rand, which
    /// the tests run for real (draws.rs).
    Answer,
    /// It draws, plays a sound or an animation, or shows text: nothing that the game's
    /// rules or its saves read. What it gives back that callers read (a width, a
    /// rectangle, a sprite) the stub gives as the function can.
    Output,
    /// It reaches the platform, which the test's world does not have: files, windows,
    /// timers, devices, the message pump, the network game's messages and sessions,
    /// the preferences. The stub answers as the platform can.
    Host,
    /// It waits for the person or runs the rest of the process: a modal screen, popup or
    /// menu, the game's loop, a turn of the people's. The stub's result is the person's
    /// answer, from the queue within what they can choose.
    Loop,
    /// It is part of the process's start-up or shutdown, or a static object's constructor
    /// or destructor that only they call: the rest of the game runs after it and before
    /// them, so its callers' tests start from what it leaves, which their worlds set up.
    StartUp,
    /// It ends or unwinds the process (exit, a runtime error, a throw the game never
    /// catches): the stub ends the state (EXIT) after its call is logged.
    Exit,
    /// The C runtime's allocator, which needs the heap that the process's start-up sets
    /// up: the stub has a heap of the tests' own.
    Heap,
    /// The stub does the part of the function's work that its callers read, as the
    /// game's does (a constructor's fields and vtable, an iterator over an array, a
    /// setter's clamp): where the copy needs what the test lacks. The stub must keep to
    /// the function exactly as far as callers read it, which its comment cites.
    Model,
    /// It ends or takes apart an object that a stub made (a popup, a form, a palette), so
    /// that the object the test holds is the stub's on both sides.
    Paired,
    /// The tester cannot copy it (a catch handler, a vector's insert).
    Uncopyable,
    /// No state reaches it: its stub traps (ud2), so a state that did would fail.
    Unreached,
}

impl Why {
    pub const ALL: [Why; 12] = [
        Why::World,
        Why::Answer,
        Why::Output,
        Why::Host,
        Why::Loop,
        Why::StartUp,
        Why::Exit,
        Why::Heap,
        Why::Model,
        Why::Paired,
        Why::Uncopyable,
        Why::Unreached,
    ];

    pub fn label(self) -> &'static str {
        match self {
            Why::World => "world",
            Why::Answer => "answer",
            Why::Output => "output",
            Why::Host => "host",
            Why::Loop => "loop",
            Why::StartUp => "start-up",
            Why::Exit => "exit",
            Why::Heap => "heap",
            Why::Model => "model",
            Why::Paired => "paired",
            Why::Uncopyable => "uncopyable",
            Why::Unreached => "unreached",
        }
    }
}
