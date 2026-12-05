#include <stdio.h>

int main(void)
{
    const char *name = "Sahil Gandhi";
    int roll_no = 21;
    const char *blood_group = "A";
    const char *student_class = "FE";
    const char *sem = "I";
    int math = 85;
    int robotics = 87;
    int digi_elec = 81;
    int c_prog = 89;
    int total = math + robotics + digi_elec + c_prog;
    double percentage = total / 4.0;

    printf("------------------------------------------------------------\n");
    printf("Name: %s\n", name);
    printf("Roll No: %d\n", roll_no);
    printf("Blood Group: %s\n", blood_group);
    printf("Class  Sem  Math  Robotics  Digi. Electronics  C Prog  Total\n");
    printf("------------------------------------------------------------\n");
    printf("%-6s %-4s %-5d %-9d %-18d %-7d %d\n",
           student_class, sem, math, robotics, digi_elec, c_prog, total);
    printf("Percentage: %.1f%%\n", percentage);
    printf("------------------------------------------------------------\n");

    return 0;
}
