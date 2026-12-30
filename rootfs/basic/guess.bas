10 REM Guess the number
20 N = RND(100)
30 T = 0
40 PRINT "I am thinking of a number between 1 and 100."
50 PRINT "Your guess";
60 INPUT G
70 T = T + 1
80 IF G < N THEN PRINT "Too small!" : GOTO 50
90 IF G > N THEN PRINT "Too big!" : GOTO 50
100 PRINT "Correct! You needed "; T; " tries."
