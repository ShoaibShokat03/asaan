// Writes a file of a million lines such as "17,name42,1234", reads it back, splits it and adds up the numbers.
package main

import (
	"fmt"
	"os"
	"strconv"
	"strings"
)

func need(err error) {
	if err != nil {
		panic(err)
	}
}

func number(text string) int {
	n, err := strconv.Atoi(text)
	need(err)
	return n
}

func writeFile() {
	var text []byte
	x := 42
	for i := 1; i <= 1000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		if i > 1 {
			text = append(text, '\n')
		}
		text = strconv.AppendInt(text, int64(i), 10)
		text = append(text, ",name"...)
		text = strconv.AppendInt(text, int64(x%1000), 10)
		text = append(text, ',')
		text = strconv.AppendInt(text, int64((x>>8)%100000), 10)
	}
	need(os.WriteFile("fair-data.txt", text, 0o644))
}

func main() {
	writeFile()
	data, err := os.ReadFile("fair-data.txt")
	need(err)
	lines, ids, names, total := 0, 0, 0, 0
	for _, line := range strings.Split(string(data), "\n") {
		parts := strings.Split(line, ",")
		id := number(parts[0])
		names += len(parts[1])
		total += number(parts[2]) * (id % 10)
		ids += id
		lines++
	}
	fmt.Println(lines, ids, names, total)
}
