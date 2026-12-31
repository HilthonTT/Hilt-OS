#include <hilt.h>

// A small BASIC interpreter, with integers and 26 variables (A - Z). Without a
// file, it is interactive: lines which start with a number are stored, and the
// others are executed.

#define MAX_LINES 1000
#define MAX_LINE 100
#define MAX_DEPTH 32 // of GOSUB, FOR and parentheses
#define MAX_FILE (MAX_LINES * MAX_LINE)

typedef struct
{
  int Number;
  char Text[MAX_LINE];
} Line;

typedef struct
{
  int Variable; // -1 for GOSUB
  int Limit, Step;
  int Line; // where to continue
  const char *Position;
} Frame;

static Line g_Lines[MAX_LINES];
static int g_LineCount = 0;
static int g_Variables[26];
static Frame g_Stack[MAX_DEPTH];
static int g_Depth;
static char g_File[MAX_FILE];

static const char *g_Position; // where we are in the current line
static int g_Current;          // index of the line, or -1 for the interactive one
static int g_Next;             // line to continue at
static const char *g_Error;    // NULL if everything is fine
static int g_Nesting;

static int ParseExpression(void);

static int Fail(const char *error)
{
  if (g_Error == NULL)
  {
    g_Error = error;
  }
  return 0;
}

// ---- Parsing ----

static char Peek(void)
{
  while (isspace(*g_Position))
  {
    g_Position++;
  }
  return *g_Position;
}

static bool Accept(char c)
{
  if (Peek() != c)
  {
    return false;
  }
  g_Position++;
  return true;
}

// Keywords are case insensitive, and must be followed by something else than a letter
static bool AcceptWord(const char *word)
{
  Peek();
  const char *position = g_Position;
  for (; *word; word++, position++)
  {
    if (toupper(*position) != *word)
    {
      return false;
    }
  }
  if (isalpha(*position))
  {
    return false;
  }
  g_Position = position;
  return true;
}

static int ParseNumber(void)
{
  int value = 0;
  while (isdigit(*g_Position))
  {
    if (__builtin_mul_overflow(value, 10, &value) || __builtin_add_overflow(value, *g_Position - '0', &value))
    {
      return Fail("the number is too big");
    }
    g_Position++;
  }
  return value;
}

static int ParseVariable(void)
{
  char c = Peek();
  if (!isalpha(c) || isalpha(g_Position[1]))
  {
    Fail("expected a variable, from A to Z");
    return 0;
  }
  g_Position++;
  return toupper(c) - 'A';
}

static int ParseFactor(void)
{
  int value = 0;
  if (++g_Nesting > MAX_DEPTH)
  {
    return Fail("the expression is too complex");
  }

  if (isdigit(Peek()))
  {
    value = ParseNumber();
  }
  else if (Accept('-'))
  {
    value = (int)(0u - (unsigned)ParseFactor());
  }
  else if (Accept('('))
  {
    value = ParseExpression();
    if (!Accept(')'))
    {
      Fail("missing )");
    }
  }
  else if (AcceptWord("RND")) // RND(n) is between 1 and n
  {
    int limit = ParseFactor();
    value = (limit > 0) ? (int)Random(limit) + 1 : Fail("RND needs a positive number");
  }
  else if (AcceptWord("ABS"))
  {
    value = ParseFactor();
    value = (value < 0) ? (int)(0u - (unsigned)value) : value;
  }
  else if (AcceptWord("TIME"))
  {
    value = GetTime();
  }
  else
  {
    value = g_Variables[ParseVariable()];
  }

  g_Nesting--;
  return value;
}

// Results which are too big wrap around, like in the CPU
static int ParseProduct(void)
{
  int value = ParseFactor();
  while (g_Error == NULL)
  {
    char sign = Peek();
    if (sign != '*' && sign != '/' && sign != '%')
    {
      break;
    }
    g_Position++;
    int right = ParseFactor();

    if (sign == '*')
    {
      value = (int)((unsigned)value * (unsigned)right);
    }
    else if (right == 0)
    {
      return Fail("division by zero");
    }
    else if (right == -1) // the only division which can overflow
    {
      value = (sign == '/') ? (int)(0u - (unsigned)value) : 0;
    }
    else
    {
      value = (sign == '/') ? value / right : value % right;
    }
  }
  return value;
}

static int ParseSum(void)
{
  int value = ParseProduct();
  while (g_Error == NULL)
  {
    if (Accept('+'))
    {
      value = (int)((unsigned)value + (unsigned)ParseProduct());
    }
    else if (Accept('-'))
    {
      value = (int)((unsigned)value - (unsigned)ParseProduct());
    }
    else
    {
      break;
    }
  }
  return value;
}

// Comparisons give 1 or 0
static int ParseExpression(void)
{
  int left = ParseSum();

  if (Accept('='))
  {
    return left == ParseSum();
  }
  if (Accept('<'))
  {
    if (Accept('>'))
    {
      return left != ParseSum();
    }
    return Accept('=') ? left <= ParseSum() : left < ParseSum();
  }
  if (Accept('>'))
  {
    return Accept('=') ? left >= ParseSum() : left > ParseSum();
  }
  return left;
}

// ---- The program ----

// Index of the line with this number, or of the first one after it
static int FindLine(int number)
{
  int index = 0;
  while (index < g_LineCount && g_Lines[index].Number < number)
  {
    index++;
  }
  return index;
}

static void StoreLine(int number, const char *text)
{
  int index = FindLine(number);
  bool exists = index < g_LineCount && g_Lines[index].Number == number;
  bool isEmpty = *text == '\0';

  if (exists && isEmpty)
  {
    g_LineCount--;
    memmove(&g_Lines[index], &g_Lines[index + 1], (g_LineCount - index) * sizeof(Line));
  }
  if (isEmpty)
  {
    return;
  }

  if (strlen(text) >= MAX_LINE || (!exists && g_LineCount == MAX_LINES))
  {
    Fail("the program is too big");
    return;
  }
  if (!exists)
  {
    memmove(&g_Lines[index + 1], &g_Lines[index], (g_LineCount - index) * sizeof(Line));
    g_LineCount++;
  }
  g_Lines[index].Number = number;
  strcpy(g_Lines[index].Text, text);
}

static void JumpTo(int number)
{
  int index = FindLine(number);
  if (g_Error != NULL)
  {
    return;
  }
  if (index == g_LineCount || g_Lines[index].Number != number)
  {
    Fail("there is no line with that number");
    return;
  }
  g_Next = index;
  g_Position = "";
}

static void ReadLine(char *line, int size)
{
  int length = 0;
  for (;;)
  {
    int key = ReadKey();
    if (key == '\n')
    {
      printf("\n");
      line[length] = '\0';
      return;
    }
    if (key == '\b' && length > 0)
    {
      length--;
      printf("\b \b");
    }
    else if (key >= ' ' && key <= '~' && length < size - 1)
    {
      line[length++] = key;
      printf("%c", key);
    }
  }
}

// ---- Statements ----

static void Print(void)
{
  bool newLine = true;

  while (Peek() != '\0' && *g_Position != ':' && g_Error == NULL)
  {
    newLine = true;
    if (Accept('"'))
    {
      while (*g_Position && *g_Position != '"')
      {
        printf("%c", *g_Position++);
      }
      if (*g_Position == '\0')
      {
        Fail("missing \"");
        return;
      }
      g_Position++;
    }
    else if (AcceptWord("CHR")) // a character, by its code
    {
      printf("%c", ParseFactor());
    }
    else
    {
      int value = ParseExpression();
      if (g_Error == NULL)
      {
        printf("%d", value);
      }
    }

    if (!Accept(';')) // which continues in the same line
    {
      break;
    }
    newLine = false;
  }

  if (newLine && g_Error == NULL)
  {
    printf("\n");
  }
}

static void Input(void)
{
  char line[MAX_LINE];
  int variable = ParseVariable();
  if (g_Error != NULL)
  {
    return;
  }

  printf("? ");
  ReadLine(line, sizeof(line));

  const char *position = g_Position;
  g_Position = line;
  g_Variables[variable] = ParseExpression();
  g_Position = position;
}

static void Push(Frame frame)
{
  if (g_Depth == MAX_DEPTH)
  {
    Fail("too many nested FOR or GOSUB");
    return;
  }
  frame.Line = g_Current;
  frame.Position = g_Position;
  g_Stack[g_Depth++] = frame;
}

static void Return(void)
{
  while (g_Depth > 0 && g_Stack[g_Depth - 1].Variable >= 0)
  {
    g_Depth--; // leave the loops of the subroutine
  }
  if (g_Depth == 0)
  {
    Fail("RETURN without GOSUB");
    return;
  }
  g_Depth--;
  g_Current = g_Stack[g_Depth].Line;
  g_Next = g_Current + 1;
  g_Position = g_Stack[g_Depth].Position;
}

static void For(void)
{
  Frame frame = {.Variable = ParseVariable(), .Step = 1};
  if (!Accept('='))
  {
    Fail("expected =");
  }
  int begin = ParseExpression();
  if (!AcceptWord("TO"))
  {
    Fail("expected TO");
  }
  frame.Limit = ParseExpression();
  if (AcceptWord("STEP"))
  {
    frame.Step = ParseExpression();
  }
  if (g_Error != NULL)
  {
    return;
  }

  // starting a loop again replaces it, for programs which leave loops with GOTO
  for (int i = g_Depth - 1; i >= 0 && g_Stack[i].Variable >= 0; i--)
  {
    if (g_Stack[i].Variable == frame.Variable)
    {
      g_Depth = i;
      break;
    }
  }
  g_Variables[frame.Variable] = begin;
  Push(frame);
}

static void Next(void)
{
  if (isalpha(Peek()))
  {
    ParseVariable(); // it is only there for the reader
  }
  if (g_Depth == 0 || g_Stack[g_Depth - 1].Variable < 0)
  {
    Fail("NEXT without FOR");
    return;
  }

  Frame *frame = &g_Stack[g_Depth - 1];
  int value;
  bool overflow = __builtin_add_overflow(g_Variables[frame->Variable], frame->Step, &value);
  g_Variables[frame->Variable] = value;

  if (overflow || (frame->Step >= 0 ? value > frame->Limit : value < frame->Limit))
  {
    g_Depth--;
    return;
  }
  g_Current = frame->Line;
  g_Next = g_Current + 1;
  g_Position = frame->Position;
}

static void ExecuteStatement(void);

static void If(void)
{
  int condition = ParseExpression();
  if (!AcceptWord("THEN"))
  {
    Fail("expected THEN");
  }
  else if (!condition)
  {
    g_Position = ""; // the rest of the line belongs to the IF
  }
  else if (isdigit(Peek()))
  {
    JumpTo(ParseNumber());
  }
  else
  {
    ExecuteStatement();
  }
}

static void Let(void)
{
  int variable = ParseVariable();
  if (!Accept('='))
  {
    Fail("I don't understand this");
    return;
  }
  int value = ParseExpression();
  if (g_Error == NULL)
  {
    g_Variables[variable] = value;
  }
}

static void ExecuteStatement(void)
{
  if (AcceptWord("REM"))
  {
    g_Position = "";
  }
  else if (AcceptWord("PRINT"))
  {
    Print();
  }
  else if (AcceptWord("INPUT"))
  {
    Input();
  }
  else if (AcceptWord("IF"))
  {
    If();
  }
  else if (AcceptWord("GOTO"))
  {
    JumpTo(ParseExpression());
  }
  else if (AcceptWord("GOSUB"))
  {
    int number = ParseExpression();
    Push((Frame){.Variable = -1});
    JumpTo(number);
  }
  else if (AcceptWord("RETURN"))
  {
    Return();
  }
  else if (AcceptWord("FOR"))
  {
    For();
  }
  else if (AcceptWord("NEXT"))
  {
    Next();
  }
  else if (AcceptWord("END"))
  {
    g_Next = g_LineCount;
    g_Position = "";
  }
  else if (AcceptWord("CLS"))
  {
    ClearScreen();
  }
  else if (AcceptWord("SLEEP"))
  {
    Sleep(max(ParseExpression(), 0));
  }
  else if (AcceptWord("COLOR"))
  {
    SetColor(ParseExpression());
  }
  else
  {
    AcceptWord("LET");
    Let();
  }
}

// Executes all the statements of a line, which are separated by colons
static void ExecuteLine(const char *text)
{
  g_Position = text;
  g_Nesting = 0;

  while (g_Error == NULL && Peek() != '\0')
  {
    if (Accept(':'))
    {
      continue;
    }
    ExecuteStatement();
    if (g_Error == NULL && Peek() != '\0' && *g_Position != ':')
    {
      Fail("I don't understand the end of this line");
    }
  }
}

static void PrintError(void)
{
  SetColor(COLOR_ERROR);
  if (g_Current >= 0 && g_Current < g_LineCount)
  {
    printf("Line %d: ", g_Lines[g_Current].Number);
  }
  printf("%s\n", g_Error);
  SetColor(COLOR_TEXT);
}

static void Run(void)
{
  memset(g_Variables, 0, sizeof(g_Variables));
  g_Depth = 0;
  g_Next = 0;

  while (g_Error == NULL && g_Next < g_LineCount)
  {
    g_Current = g_Next++;
    ExecuteLine(g_Lines[g_Current].Text);
  }
  SetColor(COLOR_TEXT);
}

// ---- Files ----

static void AddLine(char *line)
{
  g_Position = line;
  if (Peek() == '\0')
  {
    return;
  }
  if (!isdigit(*g_Position))
  {
    Fail("every line must start with a number");
    return;
  }
  int number = ParseNumber();
  if (g_Error != NULL)
  {
    return;
  }
  Peek(); // skip spaces
  StoreLine(number, g_Position);
}

static void Load(const char *path)
{
  int size = ReadFile(path, g_File, sizeof(g_File) - 1);
  if (size < 0 || size >= (int)sizeof(g_File))
  {
    Fail("can't read this file");
    return;
  }
  g_File[size] = '\0';
  g_LineCount = 0;

  char *position = g_File;
  char *line;
  while (g_Error == NULL && (line = NextLine(&position)) != NULL)
  {
    AddLine(line);
  }
}

static void Save(const char *path)
{
  uint32_t length = 0;
  for (int i = 0; i < g_LineCount; i++)
  {
    char number[12];
    int digits = 0;
    for (int value = g_Lines[i].Number; value > 0 || digits == 0; value /= 10)
    {
      number[digits++] = '0' + value % 10;
    }
    if (length + digits + strlen(g_Lines[i].Text) + 2 > sizeof(g_File))
    {
      Fail("the program is too big");
      return;
    }
    while (digits > 0)
    {
      g_File[length++] = number[--digits];
    }
    g_File[length++] = ' ';
    strcpy(&g_File[length], g_Lines[i].Text);
    length += strlen(g_Lines[i].Text);
    g_File[length++] = '\n';
  }
  if (!WriteFile(path, g_File, length))
  {
    Fail("can't write this file");
  }
}

// ---- Interactive mode ----

static bool ExecuteCommand(char *line)
{
  g_Position = line;
  if (isdigit(Peek()))
  {
    AddLine(line);
  }
  else if (AcceptWord("RUN"))
  {
    Run();
  }
  else if (AcceptWord("LIST"))
  {
    for (int i = 0; i < g_LineCount; i++)
    {
      printf("%d %s\n", g_Lines[i].Number, g_Lines[i].Text);
    }
  }
  else if (AcceptWord("NEW"))
  {
    g_LineCount = 0;
  }
  else if (AcceptWord("LOAD"))
  {
    Peek();
    Load(g_Position);
  }
  else if (AcceptWord("SAVE"))
  {
    Peek();
    Save(g_Position);
  }
  else if (AcceptWord("EXIT") || AcceptWord("QUIT"))
  {
    return false;
  }
  else
  {
    g_Next = g_LineCount;
    ExecuteLine(line);

    // GOTO, or a NEXT which goes back to the program
    while (g_Error == NULL && g_Next < g_LineCount)
    {
      g_Current = g_Next++;
      ExecuteLine(g_Lines[g_Current].Text);
    }
  }
  return true;
}

int main(int argc, char **argv)
{
  char line[MAX_LINE];
  g_Current = -1;

  if (argc > 1)
  {
    Load(argv[1]);
    if (g_Error == NULL)
    {
      Run();
    }
    if (g_Error != NULL)
    {
      PrintError();
      return 1;
    }
    return 0;
  }

  printf("Hilt BASIC. Commands: RUN, LIST, NEW, LOAD file, SAVE file, EXIT\n");
  do
  {
    if (g_Error != NULL)
    {
      PrintError();
      g_Error = NULL;
    }
    g_Current = -1;
    g_Depth = 0;
    printf("> ");
    ReadLine(line, sizeof(line));
  } while (ExecuteCommand(line));
  return 0;
}
