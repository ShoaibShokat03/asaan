// Builds one text of 2 million lines, about 40 MB, and adds up its bytes.
package main

import (
	"fmt"
	"strconv"
	"strings"
)

func main() {
	var b strings.Builder
	x, sum := 42, 0
	for i := 1; i <= 2000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		b.WriteString("item ")
		b.WriteString(strconv.Itoa(i))
		b.WriteString(": ")
		b.WriteString(strconv.Itoa(x % 100000))
		b.WriteByte('\n')
	}
	text := b.String()
	for i := 0; i < len(text); i++ {
		sum += int(text[i])
	}
	fmt.Println(len(text), sum)
}
