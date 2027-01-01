# Vitte Programming for Beginners — Lesson 1: Your First Program

**Finished lesson target:** 30 minutes · **Language:** English ·
**Environment:** terminal and Nano only · **Narration:** local English text to speech

The narration paragraphs below are spoken verbatim and are the source for the
SRT and WebVTT subtitle files. Commands, code, output, and staging notes are
not read aloud. The MP4 uses the fixed chapter durations listed in
`timeline.json`.

## 00:00–01:00 — Opening

### Narration

Welcome to Vitte Programming for Beginners. This is lesson one. We will write,
check, compile, and run a first small program using only a terminal and a
text editor. If programming is new to you, we will take each idea one step
at a time.

Programming means writing clear instructions that a computer can carry out.
Vitte is a programming language, and the Vitte compiler turns Vitte source
code into a native program for the computer that is building it. In this
lesson we will learn how to move around folders, find the compiler, save a
source file, work with values, make decisions, and repeat instructions.

A terminal is a text interface where you give commands and read results.
Commands can be repeated, saved in a script, and shared. We will use the
terminal, Nano, and the Vitte command line. Pause whenever you want to try
something yourself.

### Terminal command

`vitte --version`

### Code displayed

The title card identifies the course and lesson; no source code is required.

### Expected terminal output

The current compiler version, verified by the recording script.

### Recording instructions

Show the title in the terminal, then the local compiler version. Keep each
title readable for several seconds.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Move from the title to a plain-text diagram of the compile and run steps.

## 01:00–02:30 — Understanding compilation

### Narration

The instructions we write are called source code. We save that source code
in a source file so the computer can read it again later. This lesson uses
the file extension dot vit. A compiler is a program that checks source code
and translates it into instructions the computer can execute.

Here is the process in simple form. We write a file named main dot vit. The
Vitte compiler reads the file, checks its syntax and types, and then the
native backend generates an executable program. When we run that executable,
it performs the instructions and prints output in the terminal. The compiler
and the program it creates are two different things: the compiler is the
tool, and the executable is the result for this source program.

The current Vitte compiler uses LLVM for native code generation. LLVM is a
collection of compiler tools and libraries. It does not mean every language
feature has complete native support; unsupported code should receive a
diagnostic. Our examples stay inside the small, tested part of the language.

We will use three commands. Check analyzes a source file without making a
native program. Build compiles it to an executable. Run builds and launches
it. A successful run demonstrates native execution on this machine, which
is stronger evidence than source code that merely looks plausible.

### Terminal command

`vitte check main.vit` · `vitte build main.vit` · `vitte run main.vit`

### Code displayed

`source file → Vitte checking → LLVM native code → executable → output`

### Expected terminal output

The pipeline is displayed as explanatory terminal text; the commands are
run later against real source files.

### Recording instructions

Print the simple pipeline using terminal text. Briefly show the actual
`vittec capabilities` report and its LLVM backend status, without presenting
cross-target object emission as proof of platform support.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Clear the terminal and begin with the current folder.

## 02:30–04:30 — Terminal fundamentals

### Narration

Before writing a program, we need to know where we are. The command P W D
means print working directory. It reports the current folder. A folder, also
called a directory, can contain files and other folders. The command L S
lists the names in the current folder.

Let us create a practice folder. The command mkdir means make directory. We
give it a name, then use cd, which means change directory, to enter it. Now
P W D shows the new location and L S shows the folder contents. The command
cd dot dot moves one level up to the parent folder. A relative path starts
from the current folder. An absolute path starts from the root of the file
system. We can use either, but a relative path is often shorter while
working inside one project.

The command clear removes old text from the visible terminal area. It does
not delete files and it does not undo a program. A file name is the name we
choose for one stored item. The extension is the part after the final dot.
For example, main dot vit tells us that the file contains Vitte source.

Try each command individually so the result is easy to understand. If a
command prints an error, stop and read the first line before trying another
command. Most beginner terminal mistakes come from being in the wrong folder
or misspelling a path. You can always run P W D again to check your location.

### Terminal command

`pwd` · `ls` · `mkdir terminal-practice` · `cd terminal-practice` · `pwd` ·
`cd ..` · `clear`

### Code displayed

No Vitte source yet. The terminal shows the current path and folder names.

### Expected terminal output

The practice directory appears in the listing; P W D changes after cd.

### Recording instructions

Type one command at a time. Show the terminal-practice directory after mkdir
and the changed path after cd.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Use the compiler lookup command before opening Nano.

## 04:30–06:30 — Verify the Vitte installation

### Narration

Now we will check that the Vitte command is available. A command line
program is often called a command or executable. When we type a command
name, the shell searches the folders listed in a setting called P A T H.
Each path entry tells the shell where it can look for programs.

The command dash dash version asks Vitte to identify the compiler version.
This matters because language support can change between versions. The
command dash dash help lists commands that this installation actually
provides. We can also use command dash v vitte to ask the shell which
executable it will run. The location can differ from one computer to another.

On Windows PowerShell, the equivalent lookup is Get-Command vitte. The
program commands remain the same when the Vitte installer provides them,
but folder and shell commands can have different names. The installation
guide at vitte-lang dot org explains the current steps for each host.

This checkout has compiler version 2.1 underscore 01 dot 2026. A version
string tells us which compiler we are testing; it is not a promise that
every operating system or target has been validated. If the shell says
command not found, Vitte may not be installed, or the terminal may need to
be reopened after P A T H changed. If `vitte --version` prints an older
version than you expected, compare the path from the lookup command with the
installation you intended to use.

### Terminal command

`vitte --version` · `vitte --help` · `command -v vitte`

### Code displayed

No source code. The active compiler version and supported command names are
shown.

### Expected terminal output

`vittec 2.1_01.2026` for the recorded checkout; help lists the actual driver
commands.

### Recording instructions

Keep the command lookup path inside a temporary demonstration directory so
the recording does not expose a developer home path.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Create the project directory and open its first file in Nano.

## 06:30–08:30 — Create the first project

### Narration

We are ready to make a project. A project is a group of files that belong to
one program or task. Start by creating a folder named vitte dash lesson dash
zero one. Enter it with cd. For this first program we need only one source
file, so we will call it main dot vit.

Nano is a terminal text editor. It edits plain text directly inside the
terminal. We start it by typing nano followed by the file name. If the file
does not exist, Nano opens a new empty buffer. A buffer is the text currently
being edited. Type the source into the buffer, keeping four spaces before
the instruction inside the procedure. Those spaces show that the line
belongs to the procedure body.

At the bottom of Nano, the caret symbol means Control. Control O writes the
file to disk. Nano asks for a file name; press Enter to keep main dot vit.
Then Control X exits Nano. If Nano asks whether to save changes, choose yes
and confirm the file name. After leaving the editor, use L S to see that
main dot vit exists. Use cat with a line-number option to read the saved
file in the terminal.

The source extension is important. A misspelled extension can make a tool
fail to identify a source file, and a misspelled file name can make it look
like the file disappeared. We will check the exact name before asking the
compiler to read it.

### Terminal command

`mkdir vitte-lesson-01` · `cd vitte-lesson-01` · `nano main.vit` ·
`ls` · `cat -n main.vit`

### Code displayed

```vitte
proc main()
    println("Hello, Vitte.")
```

### Expected terminal output

The saved two-line Vitte source appears with line numbers.

### Recording instructions

Show Nano in the terminal. Type the two source lines, save with Control O,
press Enter, and exit with Control X. Do not use a graphical editor.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Read, check, build, and run the saved program.

## 08:30–11:30 — Hello, Vitte

### Narration

Our first program has two lines. The word proc means procedure. A procedure
is a named group of instructions that we can ask the program to carry out.
The special name main is the entry point: for this kind of program, the
compiler and runtime begin by calling main. The parentheses after main are
part of its declaration. They would contain parameters if this procedure
needed input from another procedure. This one has no parameters.

The next line is indented by four spaces, so it belongs to main. Vitte uses
indentation to mark the body of a procedure and the body of a condition or
loop. There are no braces around this body and no semicolon at the end of
the line. A string is a piece of text between double quotation marks.
`println` displays one value and adds a new line after it. That is why the
output appears on its own line.

First run check. It asks the compiler to analyze the file without producing
the native program. If check reports a syntax or type error, read the first
diagnostic and correct that before moving on. Here it succeeds, so we can
build. Build asks the native compiler and linker to create an executable.
The resulting file name depends on the active host convention.

Finally, run builds and launches the program. The terminal prints Hello,
Vitte. Notice that the message is output from our program, not the compiler's
version text. That simple difference is useful: compiler messages describe
the build process, while our program output comes from `println`.

Let us make a common mistake on purpose. If the text is missing its closing
quotation mark, the source is incomplete and the compiler reports an error.
Return to Nano, add the missing quote, save, and check again. We fix the
smallest cause, then repeat the exact command. This is a reliable debugging
habit even for much larger programs.

### Terminal command

`vitte check main.vit` · `vitte build main.vit` · `ls` · `vitte run main.vit`

### Code displayed

```vitte
proc main()
    println("Hello, Vitte.")
```

### Expected terminal output

```text
Hello, Vitte.
```

### Recording instructions

Show the saved source, the successful check and build, and the exact native
program output. Briefly show the malformed quote diagnostic and then the
corrected source before continuing.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Introduce names for values that stay fixed or change during a program.

## 11:30–14:30 — Variables and constants

### Narration

A value is one piece of information, such as the number 18 or the text
Hello. A name lets us refer to a value without copying the value everywhere.
In Vitte, `const` introduces a constant. A constant is a named value that
cannot be reassigned after it is created. We can use `mut` for a mutable
binding, meaning its stored value is allowed to change.

In the first example, age is an integer constant. Its type is written after
a colon. The type `i32` is a signed integer type with a thirty-two bit
representation. Room temperature is a floating-point constant, and `f64`
names a sixty-four bit floating-point type. A type is a rule that says what
kind of value a name can store and which operations make sense for it.

The program prints the names and then the values. The name is not the value:
age identifies the number 18, and room temperature identifies 20 point 5.
Because the values do not change, `const` describes the intent clearly.

Now look at the battery example. Battery percentage starts at 50. The
operator plus equals adds 10 to the existing value and stores the result
back, so the final value is 60. That update only works because the binding
begins with `mut`. Use a mutable binding for a counter, a running total, or
another value that changes as the program runs. Prefer a constant when a
value should remain fixed.

Here is a common mistake: assign 19 to the constant age. The compiler
rejects it with diagnostic E zero four zero one, saying it cannot assign to
an immutable binding. Immutable means not changeable. The error is useful;
it prevents accidental changes. We could make age mutable, but the better
correction is to keep age constant if the example should not update it.

Try a small exercise. Change the mutable counter twice and predict the final
value before running the program. Then change the same declaration to
`const` and check the diagnostic. This compares the two rules directly.

### Terminal command

`vitte run examples/02-constants.vit` · `vitte run examples/03-mutable-variables.vit` ·
`vitte check negative/constant-reassignment.vit`

### Code displayed

```vitte
const age: i32 = 18
mut battery_percentage: i32 = 50
battery_percentage += 10
```

### Expected terminal output

```text
Battery after charging:
60
```

The deliberately invalid constant assignment reports `E0401`.

### Recording instructions

Show the real E0401 diagnostic, then return to the valid constant and
mutable examples. Do not fake the error text.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Use the types to explain what integer, Boolean, string, and decimal values
mean.

## 14:30–17:30 — Primitive types

### Narration

A primitive type is a basic value category provided by the language. Vitte
spells its signed integer types `i8`, `i16`, `i32`, and `i64`. The i means
integer, and the number tells us the bit width. Signed means the type can
represent negative values as well as zero and positive values. An eight-bit
integer uses eight bits; a thirty-two bit integer uses thirty-two bits.

Vitte also has `u8`, `u16`, `u32`, and `u64`. The u means unsigned. These
types represent zero and positive values, not negative ones. A bit is one
binary digit. Eight bits make one byte, so thirty-two bits make four bytes.
You do not need to memorize every range today. The main idea is that the
type and its width affect which values are valid.

The type `Bool`, with a capital B, represents a Boolean value: either true or
false. Use it for yes-or-no facts, such as whether a ticket is available.
The type `String`, with a capital S, represents text. A string literal uses
double quotes. The types `f32` and `f64` represent floating-point numbers,
which can have a fractional part, such as 19 point 5.

The compiler checks assignments against the declared type. Assigning the
word eighteen, which is text, to an `i32` constant is a type mismatch. The
compiler reports diagnostic E zero four zero one and rejects the program.
Correct it by writing the numeric value 18, without quotation marks. If
the value really needs to be text, declare the name as `String` instead.

Our examples print signed and unsigned integers, Booleans, strings, and
floating-point values. These are all values the current checker and tested
native backend can handle in this lesson. The exact spelling matters:
`Bool` and `String` begin with capital letters, while `i32` and `f64` do
not. Read a type mismatch as a question: did I give this name the kind of
value its declaration promises?

### Terminal command

`vitte run examples/04-integer-types.vit` · `vitte run examples/05-booleans.vit` ·
`vitte run examples/06-strings.vit` · `vitte run examples/07-floating-point.vit` ·
`vitte check negative/type-mismatch.vit`

### Code displayed

```vitte
const age: i32 = 18
const is_adult: Bool = age >= 18
const greeting: String = "Hello, Vitte."
const temperature: f64 = 19.5
```

### Expected terminal output

The checked examples print their actual values, including `true`, `Hello,
Vitte.`, and the numeric values. The invalid type example reports `E0401`.

### Recording instructions

Show exact spelling and output. Demonstrate the type mismatch with the real
compiler diagnostic and then return to a valid source file.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Use whole-number values to explore arithmetic operators.

## 17:30–20:30 — Arithmetic

### Narration

Arithmetic is calculation. We will use two integer constants: left is 20
and right is 6. The plus sign adds them, so the result is 26. The minus sign
subtracts right from left, which gives 14. The asterisk multiplies, giving
120. The slash divides. With integer operands, the result is integer
division: the fractional part is discarded, so 20 divided by 6 gives 3.

The percent sign gives the remainder after division. Six fits into 20 three
times, and two is left over, so 20 percent 6 gives 2. This operator is
useful when we want to know whether a number is even. If dividing by 2
leaves remainder zero, the number is even. If the remainder is one, the
number is odd.

Let us run the calculator example and read the outputs in the same order as
the expressions in the source. If an answer surprises you, trace each
operation with paper before changing the code. The source and output give us
a small, repeatable experiment.

Floating-point division is different because the result may include a
fraction. Use a floating-point type when a calculation needs decimal values,
such as a temperature or price. Do not use integer division for a value
that must preserve a fraction.

Division by zero means asking for a quotient when the divisor is zero. That
operation has no ordinary finite result. Do not build a program that assumes
the compiler can turn every invalid arithmetic operation into a normal
answer. A reliable program checks that the divisor is nonzero before it
divides. We will leave error handling for a later lesson.

Try changing the two constants. Before running, predict the sum, difference,
product, quotient, and remainder. Then run the program and compare each
answer. This is a simple test: one known input, one predicted result, and
one observed result.

### Terminal command

`vitte run examples/08-arithmetic.vit`

### Code displayed

```vitte
const left: i32 = 20
const right: i32 = 6
println(left + right)
println(left / right)
println(left % right)
```

### Expected terminal output

The five lines are `26`, `14`, `120`, `3`, and `2`.

### Recording instructions

Keep the expressions and five output lines visible together. Explain that
integer division does not display a fractional part.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Turn comparisons into Boolean rules.

## 20:30–23:00 — Comparisons and Booleans

### Narration

A comparison asks a question about two values and produces a Boolean result.
The less-than sign asks whether the left value is smaller. Greater than asks
whether it is larger. Less than or equal includes equality. Greater than or
equal also includes equality. Two equal signs test whether values are equal;
one equal sign by itself is assignment. An exclamation mark followed by an
equal sign tests whether values are different.

For age 18, the rule age less than 18 is false. The rule age greater than
or equal to 18 is true. Equality with 18 is true, and not equal to 18 is
false. These outputs let us check our interpretation of the comparison
operators directly.

Logical operators combine Boolean rules. The word and is true when both
sides are true. The word or is true when at least one side is true. The
word not reverses a Boolean result: not true becomes false, and not false
becomes true. For example, a person can enter if the person is at least 18
and has a ticket. If either fact is false, the combined rule is false.

Boundary values are important. “Under 18” includes 17, but it does not
include 18. “At least 18” begins at 18. If a rule says a temperature is
greater than 30, the value 30 itself does not satisfy it. When you write a
comparison, say the rule aloud and test the exact boundary value.

Here is a quick exercise. Predict whether age less than 18 and age greater
than or equal to 18 are true for ages 17, 18, and 19. Then change the age
constant in the program, run it again, and compare the result with your
prediction. Testing the boundary prevents off-by-one mistakes.

### Terminal command

`vitte run examples/09-comparisons.vit` · `vitte run examples/10-logical-operators.vit`

### Code displayed

```vitte
const can_enter: Bool = age >= 18 and has_ticket
const is_minor: Bool = not (age >= 18)
```

### Expected terminal output

The comparison example prints `false`, `true`, `true`, `false`; the logical
example prints `true` and `false`.

### Recording instructions

Show each comparison and logical output. Highlight the distinction between
one equals sign and two equals signs using terminal text.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Use a Boolean comparison to choose one of two code paths.

## 23:00–25:30 — Conditional statements

### Narration

A conditional statement chooses which instructions to run. The word `if`
starts a condition. The indented body runs when the condition is true. The
word `else` introduces the other body, which runs when the condition is
false. The indentation shows where each body begins and ends. Four spaces
are used for one level in the examples.

Our age example asks whether age is less than 18. If the answer is yes, the
program prints Under 18. Otherwise, it prints At least 18. The condition
is evaluated when the program runs, so changing the constant can change the
output without changing the branch logic.

For a temperature example, we use three categories. Below 19 is Cool. Exactly
19 is Comfortable. Above 19 is Warm. The `elif` word means else if: only
when the earlier condition was false, check the next condition. The final
`else` covers values not matched earlier. Order matters. If an earlier
condition is too broad, a later branch might never run.

We will predict before we run each boundary. At 18, the first condition is
true, so the result should be Cool. At 19, the first condition is false and
the equality condition is true, so the result should be Comfortable. At 20,
both earlier conditions are false, so the final branch should say Warm.
Run the three checked cases and compare the observed lines with those
predictions.

A common mistake is to indent the body by the wrong amount. The parser
reports an indentation error rather than guessing which block you meant.
Use four spaces consistently, save the file, and run check again. When a
conditional behaves unexpectedly, inspect the condition and boundary before
rewriting the whole program.

### Terminal command

`vitte run examples/11-conditions.vit` · run the temperature source with 18,
19, and 20 in turn.

### Code displayed

```vitte
if temperature < 19
    println("Cool")
elif temperature == 19
    println("Comfortable")
else
    println("Warm")
```

### Expected terminal output

`18 → Cool` · `19 → Comfortable` · `20 → Warm`

### Recording instructions

Show actual compiler runs for each boundary value, with the predicted result
spoken before each run.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Replace a repeated sequence of instructions with a `while` loop.

## 25:30–27:00 — Introduction to while loops

### Narration

A loop repeats a group of instructions. A `while` loop checks a condition
before each repetition. Our counter starts at zero. While counter is less
than or equal to four, the program prints it and adds one. When counter
becomes five, the condition is false and the loop stops.

The counter has three parts: a starting value, a condition that decides
whether to continue, and an update that moves toward stopping. If you forget
the update, the condition may stay true forever. That is called an infinite
loop. Press Control C in the terminal to interrupt a running program you
need to stop. Better still, inspect the counter and stopping condition
before you run.

The even-number example starts at one and continues through twenty. It tests
whether the remainder after division by two is zero. Only then does it print
the number. It still adds one on every iteration, including odd numbers, so
the counter always progresses. Read the output as evidence of both the loop
condition and the remainder test.

### Terminal command

`vitte run examples/13-while-counter.vit` · `vitte run examples/14-even-counter.vit`

### Code displayed

```vitte
mut counter: i32 = 0
while counter <= 4
    println(counter)
    counter += 1
```

### Expected terminal output

The counter prints zero through four. The even-number program prints two
through twenty in steps of two.

### Recording instructions

Show the counter update next to the stopping condition. Keep all loop output
visible long enough to read.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Apply the lesson with three short practical exercises.

## 27:00–29:00 — Practical exercises

### Narration

Now pause the video and try three exercises. The first is to add two
integers. Use two constants, create a total from their sum, and print the
total. The supplied solution uses 20 and 22, so its output is 42. Change
either value and predict the new answer before running it.

The second exercise classifies an age as under 18 or at least 18. Use an
if and else. Test 17, 18, and 19. Be especially careful with 18: the phrase
“at least 18” includes the boundary. The validator runs all three values so
you can see that the condition matches the wording.

The third exercise controls a heater. Turn it on below 19 degrees and off
at 19 or above. Test 18, 19, and 20. The solution uses one comparison and
two outputs. Make the condition match the words “below 19”; do not use less
than or equal if the heater should turn off at exactly 19.

There are ten starter exercises in the course folder, from a greeting to a
loop that prints even numbers. Each has a separate solution, and the
validation script checks source, native execution, expected output, and the
age, battery, and heater boundaries. If you are new to programming, finishing
one exercise carefully is more useful than rushing through all ten.

Here is a useful question for each exercise: what result do I expect before
I press Enter? Write that prediction down. Then compare it with the real
compiler and program output. That practice connects the source, the rule,
and the observed behavior.

### Terminal command

`vitte run solutions/04-add-two-integers.vit` ·
`vitte run solutions/06-adult-age.vit` · `vitte run solutions/08-heater.vit`

### Code displayed

The three solution files are shown separately; starter files remain
available under `exercises/`.

### Expected terminal output

`42` · `At least 18` · `Heater on` for the supplied solution values.

### Recording instructions

Show the objective, allow a short pause, then reveal and run each solution.
Do not run an incomplete starter as if it were the finished answer.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Review the main ideas and end with the official Vitte site.

## 29:00–30:00 — Conclusion

### Narration

Today you used the terminal to find a folder, create a project, edit a Vitte
source file, check it, build it, and run it. You learned constants and
mutable values, primitive types, arithmetic, Boolean comparisons,
conditionals, and a finite while loop. Every example and solution in this
lesson can be validated with the supplied script.

Keep these commands close: P W D to see your folder, L S to list files, cd
to move between folders, `vitte check` to analyze source, and `vitte run` to
build and execute a program. If a result is wrong, compare the first
diagnostic and the exact source before changing more than one thing.

The next lesson will build on these foundations with more procedures and
program structure. Find installation instructions and language information
at vitte-lang dot org. Thank you for learning with me. Keep experimenting,
and I will see you in the next Vitte lesson.

### Terminal command

`vitte --version` and `vitte run examples/01-hello-world.vit`

### Code displayed

The course title, version, and official site address.

### Expected terminal output

`Hello, Vitte.`

### Recording instructions

End on a terminal title card with `https://vitte-lang.org/` readable. Hold
the final card to the end of the video.

### Subtitle text

Generated verbatim from this narration block.

### Transition

Fade to black after the final spoken sentence.
