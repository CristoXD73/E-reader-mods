import SwiftUI

/// Everything there is to get: books, museum pictures, manga, typefaces and small apps for the reader.
struct BrowseView: View {
    @EnvironmentObject var model: AppModel
    @AppStorage("browse") private var place = "Books"

    private static let places = ["Books", "Wallpapers", "Manga", "Fonts", "Apps"]

    @AppStorage("appsView") private var appsView = "reels"

    var body: some View {
        if place == "Apps", appsView == "reels" {
            ZStack(alignment: .top) {
                AppReels { appsView = "grid" }
                chips.padding(.vertical, 10)
            }
            .foregroundStyle(Look.bone)
        } else {
            VStack(spacing: 0) {
                chips.padding(.vertical, 10)
                switch place {
                case "Wallpapers": MuseumView()
                case "Manga": WebPane(url: model.page("manga.html")).ignoresSafeArea(edges: .bottom)
                case "Fonts": FontsView()
                case "Apps": AppsView { appsView = "reels" }
                default: StoreView()
                }
            }
            .foregroundStyle(Look.bone)
        }
    }

    private var chips: some View { Chips(names: Self.places, chosen: place, tint: Look.sky) { place = $0 } }
}

// MARK: - Books

struct StoreView: View {
    struct Library: Codable, Hashable { var name: String; var url: String }

    @EnvironmentObject var model: AppModel
    @AppStorage("libraries") private var kept = Data()
    @State private var subject = "Popular"
    @State private var library: Library?
    @State private var shelf = Catalog.Shelf()
    @State private var trail: [Catalog.Shelf] = []
    @State private var what = ""
    @State private var busy = false
    @State private var why = ""
    @State private var turn = 0
    @State private var shown: StoreBook?
    @State private var adding = false
    @State private var address = ""

    private var libraries: [Library] { (try? JSONDecoder().decode([Library].self, from: kept)) ?? [] }
    private let columns = Array(repeating: GridItem(.flexible(), spacing: 14, alignment: .top), count: 3)

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                HStack(spacing: 10) {
                    SearchField(prompt: library == nil ? "Title or author" : "Search \(library?.name ?? "")", text: $what) { search() }
                    Menu {
                        Button("Project Gutenberg") { enter(nil) }
                        ForEach(libraries, id: \.self) { one in Button(one.name) { enter(one) } }
                        Divider()
                        Button("Add your own library") { address = ""; adding = true }
                        if let library { Button("Remove \(library.name)", role: .destructive) { save(libraries.filter { $0 != library }); enter(nil) } }
                    } label: {
                        Image(systemName: "books.vertical").font(.system(size: 18)).frame(width: 48, height: 48).background(Look.raised, in: RoundedRectangle(cornerRadius: 16))
                    }
                    .buttonStyle(.plain).accessibilityLabel("Libraries")
                }
                .padding(.horizontal, 20)

                if library == nil {
                    Chips(names: Catalog.subjects.map(\.name), chosen: subject, tint: Look.sky) { name in
                        subject = name; what = ""; trail = []
                        if let url = Catalog.subjects.first(where: { $0.name == name })?.url { load { try Catalog.look(url) } }
                    }
                }

                if !trail.isEmpty {
                    Button { if let last = trail.popLast() { turn += 1; busy = false; why = ""; shelf = last } } label: {
                        Label(shelf.title.isEmpty ? "Back" : shelf.title, systemImage: "chevron.left").font(Look.font(18)).frame(minHeight: 44).contentShape(Rectangle())
                    }
                    .buttonStyle(.plain).padding(.horizontal, 20)
                }

                if !why.isEmpty {
                    VStack(alignment: .leading, spacing: 10) {
                        Text(why).font(Look.font(17)).foregroundStyle(Look.quiet)
                        Pill("Try again") { again() }
                    }
                    .padding(.horizontal, 20)
                }

                LazyVGrid(columns: columns, spacing: 20) {
                    ForEach(shelf.books) { book in
                        Button { open(book) } label: { tile(book) }.buttonStyle(.plain)
                    }
                }
                .padding(.horizontal, 20)
                .opacity(busy && !shelf.books.isEmpty ? 0.45 : 1)

                if busy { ProgressView().tint(Look.sky).frame(maxWidth: .infinity, minHeight: 80) } else if !shelf.next.isEmpty {
                    Pill("More books", wide: true) { more() }.padding(.horizontal, 20)
                } else if shelf.books.isEmpty, why.isEmpty {
                    Text("Nothing was found.").font(Look.font(17)).foregroundStyle(Look.quiet).padding(.horizontal, 20)
                }
            }
            .padding(.bottom, 100)
        }
        .scrollIndicators(.hidden)
        .scrollDismissesKeyboard(.immediately)
        .onAppear { if shelf.books.isEmpty { again() } }
        .sheet(item: $shown) { book in BookSheet(book: book, home: library != nil).environmentObject(model) }
        .alert("Add your own library", isPresented: $adding) {
            TextField("192.168.0.5:8080/opds", text: $address)
            Button("Add") { add() }
            Button("Cancel", role: .cancel) {}
        } message: { Text("Calibre and many others have an address for reading apps, called OPDS.") }
    }

    private func tile(_ book: StoreBook) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Cover(book: book)
            Text(book.title).font(Look.font(15, .medium)).lineLimit(2)
            Text(book.by).font(Look.font(13)).foregroundStyle(Look.quiet).lineLimit(1)
        }
        .multilineTextAlignment(.leading)
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
        .accessibilityElement(children: .combine)
    }

    private func open(_ book: StoreBook) {
        guard book.epub.isEmpty, book.deep.isEmpty else { shown = book; return }
        let home = library != nil, before = shelf
        load(then: { trail.append(before) }) { try Catalog.look(book.open, home: home) }
    }

    private func enter(_ one: Library?) {
        library = one; what = ""; trail = []; subject = "Popular"; shelf = Catalog.Shelf()
        again()
    }

    private func again() {
        let url = library?.url ?? Catalog.subjects.first { $0.name == subject }?.url ?? Catalog.gutenberg, home = library != nil
        load { try Catalog.look(url, home: home) }
    }

    private func search() {
        let words = what.trimmingCharacters(in: .whitespaces), here = shelf, home = library != nil
        guard !words.isEmpty else { return again() }
        subject = ""; trail = []
        load { try Catalog.search(here.search.isEmpty && !home ? Catalog.look(Catalog.gutenberg) : here, words, home: home) }
    }

    private func more() {
        let next = shelf.next, home = library != nil, before = shelf.books
        load {
            var page = try Catalog.look(next, home: home)
            let known = Set(before.map(\.id))
            page.books = before + page.books.filter { !known.contains($0.id) }
            if page.books.count == before.count { page.next = "" }
            return page
        }
    }

    private func load(then: @escaping () -> Void = {}, _ work: @escaping () throws -> Catalog.Shelf) {
        turn += 1
        let mine = turn
        busy = true; why = ""
        DispatchQueue.global(qos: .userInitiated).async {
            let found = Result { try work() }
            DispatchQueue.main.async {
                guard mine == turn else { return }
                busy = false
                switch found {
                case .success(let page): then(); shelf = page
                case .failure(let error): why = error.localizedDescription
                }
            }
        }
    }

    private func add() {
        let typed = address.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !typed.isEmpty else { return }
        // At home there is mostly no https.
        let url = typed.contains("://") ? typed : (URL(string: "https://" + typed).map(Net.isPublic) == true ? "https://" : "http://") + typed
        let one = Library(name: URL(string: url)?.host ?? typed, url: url)
        if !libraries.contains(one) { save(libraries + [one]) }
        enter(one)
    }

    private func save(_ all: [Library]) { kept = (try? JSONEncoder().encode(all)) ?? Data() }
}

/// The book's own cover in colour, or a cloth binding with its title.
struct Cover: View {
    var book: StoreBook

    private static let cloths = [Color(red: 0.55, green: 0.20, blue: 0.22), Color(red: 0.16, green: 0.36, blue: 0.42), Color(red: 0.30, green: 0.40, blue: 0.24),
                                 Color(red: 0.62, green: 0.42, blue: 0.14), Color(red: 0.32, green: 0.26, blue: 0.48), Color(red: 0.20, green: 0.28, blue: 0.48)]

    var body: some View {
        Color.clear.aspectRatio(2 / 3, contentMode: .fit)
            .overlay {
                AsyncImage(url: URL(string: book.cover)) { image in image.resizable().scaledToFill() } placeholder: { cloth }
            }
            .clipShape(RoundedRectangle(cornerRadius: 5))
    }

    private var cloth: some View {
        ZStack(alignment: .topLeading) {
            Self.cloths[book.title.unicodeScalars.reduce(0) { ($0 &* 31 &+ Int($1.value)) & 0xffff } % Self.cloths.count]
            Text(book.title).font(Look.font(15, .medium)).foregroundStyle(Look.bone).lineLimit(5).minimumScaleFactor(0.7).padding(10)
        }
    }
}

private struct BookSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    var book: StoreBook
    var home: Bool

    var body: some View {
        VStack(spacing: 18) {
            Cover(book: book).frame(maxHeight: 300).padding(.top, 34)
            VStack(spacing: 5) {
                Text(book.title).font(Look.font(24)).lineLimit(3)
                Text(book.by).font(Look.font(17)).foregroundStyle(Look.quiet).lineLimit(2)
            }
            .multilineTextAlignment(.center)
            Spacer(minLength: 0)
            Pill("Send to \(model.readerName)", tint: Look.sky, wide: true) {
                let book = book, home = home
                model.take(book.title) { [try Catalog.fetch(book, home: home)] }
                dismiss()
            }
        }
        .padding(.horizontal, 24).padding(.bottom, 16)
        .foregroundStyle(Look.bone)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Look.ink.ignoresSafeArea())
        .presentationDetents([.fraction(0.72), .large])
        .presentationDragIndicator(.visible)
    }
}

// MARK: - Wallpapers

struct MuseumView: View {
    @EnvironmentObject var model: AppModel
    @State private var theme = "Hokusai"
    @State private var what = ""
    @State private var works: [Museum.Work] = []
    @State private var from = 0
    @State private var more = false
    @State private var busy = false
    @State private var why = ""
    @State private var turn = 0
    @State private var shown: Museum.Work?

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                SearchField(prompt: "Search the museum", text: $what) { theme = ""; load(fresh: true) }.padding(.horizontal, 20)
                Chips(names: Museum.themes, chosen: theme, tint: Look.sky) { theme = $0; what = ""; load(fresh: true) }
                HStack(alignment: .top, spacing: 14) {
                    ForEach(0..<2, id: \.self) { side in
                        LazyVStack(spacing: 14) {
                            ForEach(Array(works.enumerated().filter { $0.offset % 2 == side }), id: \.element.id) { _, work in
                                Button { shown = work } label: {
                                    AsyncImage(url: URL(string: work.picture)) { image in image.resizable().scaledToFit() } placeholder: { Look.raised.frame(height: 220) }
                                        .clipShape(RoundedRectangle(cornerRadius: 8))
                                }
                                .buttonStyle(.plain)
                                .accessibilityLabel("\(work.title), \(work.by)")
                            }
                        }
                    }
                }
                .padding(.horizontal, 20)
                if !why.isEmpty { Text(why).font(Look.font(17)).foregroundStyle(Look.quiet).padding(.horizontal, 20) }
                if busy { ProgressView().tint(Look.sky).frame(maxWidth: .infinity, minHeight: 80) } else if more {
                    Pill("More pictures", wide: true) { load(fresh: false) }.padding(.horizontal, 20)
                } else if works.isEmpty, why.isEmpty { Text("Nothing was found.").font(Look.font(17)).foregroundStyle(Look.quiet).padding(.horizontal, 20) }
                Text("Free pictures from the Cleveland Museum of Art").font(Look.font(14)).foregroundStyle(Look.quiet).padding(.horizontal, 20)
            }
            .padding(.bottom, 100)
        }
        .scrollIndicators(.hidden)
        .scrollDismissesKeyboard(.immediately)
        .onAppear { if works.isEmpty { load(fresh: true) } }
        .sheet(item: $shown) { work in WorkSheet(work: work).environmentObject(model) }
    }

    private func load(fresh: Bool) {
        turn += 1
        let mine = turn, start = fresh ? 0 : from, words = theme.isEmpty ? what : theme
        if fresh { works = [] }
        busy = true; why = ""; more = false
        DispatchQueue.global(qos: .userInitiated).async {
            let found = Result { try Museum.look(words, from: start) }
            DispatchQueue.main.async {
                guard mine == turn else { return }
                busy = false
                from = start + 40
                switch found {
                case .success(let new):
                    let known = Set(works.map(\.id))
                    works += new.filter { !known.contains($0.id) }
                    more = !new.isEmpty
                case .failure(let error): why = error.localizedDescription
                }
            }
        }
    }
}

/// In colour as the museum shows it, and in the reader's four greys as it will look there.
private struct WorkSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    var work: Museum.Work
    @State private var raw: Data?
    @State private var look: Data?
    @State private var why = ""

    var body: some View {
        VStack(spacing: 16) {
            HStack(alignment: .center, spacing: 16) {
                AsyncImage(url: URL(string: work.picture)) { image in image.resizable().scaledToFit() } placeholder: { ProgressView().tint(Look.sky) }
                    .clipShape(RoundedRectangle(cornerRadius: 6))
                    .frame(maxWidth: .infinity)
                Group {
                    if let look, let image = ControlView.image(look) { image.resizable().scaledToFit() } else if why.isEmpty { ProgressView().tint(Look.sky) } else { Text(why).font(Look.font(15)) }
                }
                .aspectRatio(3 / 5, contentMode: .fit)
                .clipShape(RoundedRectangle(cornerRadius: 4))
                .padding(5).padding(.bottom, 14)
                .background(.black, in: RoundedRectangle(cornerRadius: 11))
                .overlay(RoundedRectangle(cornerRadius: 11).strokeBorder(Look.bone.opacity(0.2)))
                .frame(maxWidth: .infinity)
                .accessibilityLabel("How it looks on the reader")
            }
            .frame(maxHeight: 330)
            .padding(.top, 34)
            VStack(spacing: 4) {
                Text(work.title).font(Look.font(20)).lineLimit(3)
                Text(work.by).font(Look.font(16)).foregroundStyle(Look.quiet).lineLimit(2)
            }
            .multilineTextAlignment(.center)
            Spacer(minLength: 0)
            Group {
                Pill("Use as sleep screen", tint: Look.sky, wide: true) { send(sleep: true) }
                Pill("Send to wallpapers", wide: true) { send(sleep: false) }
            }
            .disabled(raw == nil).opacity(raw == nil ? 0.45 : 1)
        }
        .padding(.horizontal, 24).padding(.bottom, 16)
        .foregroundStyle(Look.bone)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Look.ink.ignoresSafeArea())
        .presentationDetents([.large])
        .presentationDragIndicator(.visible)
        .onAppear(perform: fetch)
    }

    private var name: String { String(FileFit.fileName(work.title).prefix(60)) + ".jpg" }

    private func fetch() {
        let url = work.picture, name = name
        DispatchQueue.global(qos: .userInitiated).async {
            let made = Result { () throws -> (Data, Data) in
                let data = try Net.get(url, most: 30 << 20).data
                return (data, try FileFit.fit(name: name, data: data).look)
            }
            DispatchQueue.main.async {
                switch made {
                case .success(let (data, seen)): raw = data; look = seen
                case .failure(let error): why = error.localizedDescription
                }
            }
        }
    }

    private func send(sleep: Bool) {
        guard let raw else { return }
        let name = name
        model.take(work.title, sleep: sleep) { [(name, raw)] }
        dismiss()
    }
}

// MARK: - Typefaces

struct FontsView: View {
    @EnvironmentObject var model: AppModel
    @State private var asked: Set<String> = []

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 0) {
                Text("Choose them on the reader under Settings, Reader, Text Settings.").font(Look.font(16)).foregroundStyle(Look.quiet).padding(.bottom, 10)
                ForEach(FreeFont.all) { font in
                    HStack(spacing: 14) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text(font.name).font(Look.font(20))
                            Text(font.about).font(Look.font(15)).foregroundStyle(Look.quiet)
                        }
                        Spacer(minLength: 0)
                        if asked.contains(font.id) { Image(systemName: "checkmark").foregroundStyle(Look.sky).frame(width: 60).accessibilityLabel("Asked for") } else {
                            Pill("Send") { asked.insert(font.id); model.take(font.name) { try font.fetch() } }.accessibilityLabel("Send \(font.name)")
                        }
                    }
                    .padding(.vertical, 12)
                    Rectangle().fill(Look.bone.opacity(0.1)).frame(height: 1)
                }
            }
            .padding(.horizontal, 20).padding(.top, 4).padding(.bottom, 100)
        }
        .scrollIndicators(.hidden)
    }
}
