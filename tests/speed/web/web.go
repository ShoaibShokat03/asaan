// Go has no SQLite built in, so /rows is missing here.
package main

import (
	"encoding/json"
	"fmt"
	"html"
	"net/http"
	"os"
	"strconv"
	"strings"
)

type Numbers struct {
	Name    string `json:"name"`
	Numbers []int  `json:"numbers"`
	Ok      bool   `json:"ok"`
}

func send(w http.ResponseWriter, kind string, body []byte) {
	w.Header().Set("Content-Type", kind+"; charset=utf-8")
	w.Header().Set("Content-Length", strconv.Itoa(len(body)))
	w.Write(body)
}

func main() {
	head, err := os.ReadFile(os.Getenv("HEAD_FILE"))
	if err != nil {
		panic(err)
	}
	http.HandleFunc("/", func(w http.ResponseWriter, r *http.Request) {
		var b strings.Builder
		b.Write(head)
		b.WriteString("<h1 class=\"an-heading\">" + html.EscapeString("Hello") + "</h1>\n")
		for i := 1; i <= 5; i++ {
			b.WriteString("<p class=\"an-text\">" + html.EscapeString(fmt.Sprintf("Line %d: 1 < 2 & more", i)) + "</p>\n")
		}
		b.WriteString("</main>\n</body>\n</html>\n")
		send(w, "text/html", []byte(b.String()))
	})
	http.HandleFunc("/json", func(w http.ResponseWriter, r *http.Request) {
		body, _ := json.Marshal(Numbers{"Asaan", []int{1, 2, 3, 4, 5}, true})
		send(w, "application/json", body)
	})
	panic(http.ListenAndServe("127.0.0.1:"+os.Getenv("PORT"), nil))
}
