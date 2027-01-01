# Lesson 1 exercises

Try the numbered starter files in `exercises/` before opening the matching
file in `solutions/`. All programs are complete, valid Vitte source; the
starter behavior is intentionally unfinished for the exercise objective.

| Exercise | Objective | Difficulty | Time | Hint |
| --- | --- | --- | ---: | --- |
| 01 Hello World | Replace the placeholder with a greeting. | Very easy | 2 min | A string goes between double quotes. |
| 02 Constant | Choose and display a whole number. | Very easy | 3 min | A `const` is a named value that cannot be reassigned. |
| 03 Mutable integer | Update a counter twice. | Easy | 4 min | A variable that changes begins with `mut`. |
| 04 Add two integers | Add two values and print the sum. | Easy | 5 min | Store `left + right` in `total`. |
| 05 Compare numbers | Say whether the left value is smaller, equal, or larger. | Easy | 6 min | Compare with `<` and `==`. |
| 06 Adult age | Classify 17, 18, and 19 against the 18-year boundary. | Easy | 6 min | “At least 18” includes 18. |
| 07 Battery level | Classify a percentage as Critical, Low, Good, or Full. | Medium | 8 min | Test the lower threshold of each range first. |
| 08 Heater | Turn a heater on below 19 degrees. | Easy | 5 min | At 19 degrees the condition is false. |
| 09 Count to ten | Print every integer from 0 through 10. | Medium | 7 min | Choose a condition that still includes 10. |
| 10 Even numbers | Print even values from 1 through 20. | Medium | 8 min | A value is even when its remainder after division by 2 is 0. |

Run all source, expected-output, and threshold checks from the repository root:

```sh
./courses/beginner/lesson-01/scripts/validate-examples.sh
```

The age tests cover 17, 18, and 19. Battery tests cover 9, 10, 49, 50, 79,
80, and 100. Heater tests cover 18, 19, and 20. These are source-level
constant substitutions because the lesson does not assume a console-input
API.
