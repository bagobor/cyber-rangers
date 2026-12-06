#include "sim/quest.h"
#include "sim/skills.h"
#include "sim/contracts.h"
#include "sim/standing.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace cr {

namespace {

std::string trim(const std::string& s)
{
	size_t a = 0, b = s.size();
	while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
	while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
	return s.substr(a, b - a);
}

bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }

/// "word rest of line" -> word, rest
std::pair<std::string, std::string> head(const std::string& s)
{
	const size_t sp = s.find(' ');
	if (sp == std::string::npos) return { s, "" };
	return { s.substr(0, sp), trim(s.substr(sp + 1)) };
}

bool isName(const std::string& s)
{
	if (s.empty()) return false;
	for (char c : s)
		if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
	return true;
}

bool parseInt(const std::string& s, int& out)
{
	if (s.empty()) return false;
	size_t i = 0;
	if (s[0] == '-' || s[0] == '+') i = 1;
	if (i == s.size()) return false;
	for (size_t k = i; k < s.size(); ++k)
		if (!std::isdigit(static_cast<unsigned char>(s[k]))) return false;
	out = std::stoi(s);
	return true;
}

/// "trust >= 2 & minutes > 0"
bool parseConds(const std::string& s, std::vector<QuestCond>& out)
{
	std::stringstream ss(s);
	std::string part;
	while (std::getline(ss, part, '&')) {
		part = trim(part);
		static const std::pair<const char*, QuestCond::Op> ops[] = { { ">=", QuestCond::Op::Ge }, { "<=", QuestCond::Op::Le },
			{ "==", QuestCond::Op::Eq }, { "!=", QuestCond::Op::Ne }, { ">", QuestCond::Op::Gt }, { "<", QuestCond::Op::Lt } };
		bool found = false;
		for (const auto& [tok, op] : ops) {
			const size_t at = part.find(tok);
			if (at == std::string::npos) continue;
			QuestCond c;
			c.var = trim(part.substr(0, at));
			c.op = op;
			if (!isName(c.var) || !parseInt(trim(part.substr(at + std::string(tok).size())), c.value)) return false;
			out.push_back(c);
			found = true;
			break;
		}
		if (!found) return false;
	}
	return !out.empty();
}

/// "trust+1 minutes-2 pay=0"
bool parseEffects(const std::string& s, std::vector<QuestEffect>& out)
{
	std::stringstream ss(s);
	std::string tok;
	while (ss >> tok) {
		const size_t at = tok.find_first_of("+-=", 1);
		if (at == std::string::npos) return false;
		QuestEffect e;
		e.var = tok.substr(0, at);
		e.op = tok[at];
		if (!isName(e.var) || !parseInt(tok.substr(at + 1), e.value) || tok[at + 1] == '-' || tok[at + 1] == '+') return false;
		out.push_back(e);
	}
	return true;
}

/// "auditor" or "vault 40% alarm"
bool parseTarget(const std::string& s, QuestChoice& c)
{
	std::stringstream ss(s);
	std::vector<std::string> t;
	std::string tok;
	while (ss >> tok) t.push_back(tok);
	if (t.size() == 1 && isName(t[0])) {
		c.go = t[0];
		return true;
	}
	if (t.size() == 3 && isName(t[0]) && isName(t[2]) && t[1].size() > 1 && t[1].back() == '%') {
		int p = 0;
		if (!parseInt(t[1].substr(0, t[1].size() - 1), p) || p <= 0 || p >= 100) return false;
		c.go = t[0];
		c.chance = p;
		c.otherwise = t[2];
		return true;
	}
	return false;
}

bool holds(const std::map<std::string, int>& vars, const std::vector<QuestCond>& when)
{
	for (const QuestCond& c : when) {
		const auto it = vars.find(c.var);
		const int v = it == vars.end() ? 0 : it->second;
		bool ok = false;
		switch (c.op) {
		case QuestCond::Op::Ge: ok = v >= c.value; break;
		case QuestCond::Op::Le: ok = v <= c.value; break;
		case QuestCond::Op::Gt: ok = v > c.value; break;
		case QuestCond::Op::Lt: ok = v < c.value; break;
		case QuestCond::Op::Eq: ok = v == c.value; break;
		case QuestCond::Op::Ne: ok = v != c.value; break;
		}
		if (!ok) return false;
	}
	return true;
}

void apply(std::map<std::string, int>& vars, const std::vector<QuestEffect>& effects)
{
	for (const QuestEffect& e : effects) {
		int& v = vars[e.var];
		if (e.op == '+') v += e.value;
		else if (e.op == '-') v -= e.value;
		else v = e.value;
	}
}

std::string fill(const QuestRun& r, const std::string& text)
{
	std::string out;
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] == '{') {
			const size_t close = text.find('}', i);
			if (close != std::string::npos) {
				const std::string key = text.substr(i + 1, close - i - 1);
				if (const auto v = r.vars.find(key); v != r.vars.end()) {
					out += std::to_string(v->second);
					i = close;
					continue;
				}
				if (const auto n = r.names.find(key); n != r.names.end()) {
					out += n->second;
					i = close;
					continue;
				}
			}
		}
		out += text[i];
	}
	return out;
}

/// Enters a node: its effects, then the rules, which may send the run on.
void enter(QuestRun& r, int node)
{
	const QuestDef& q = *r.def;
	for (int hop = 0; hop < 8; ++hop) {
		r.node = node;
		const QuestNode& n = q.nodes[size_t(node)];
		apply(r.vars, n.enter);
		if (n.end != 0) {
			r.outcome = n.end;
			return;
		}
		int next = -1;
		for (const QuestRule& rule : q.rules)
			if (holds(r.vars, rule.when)) {
				next = q.node(rule.go);
				break;
			}
		if (next < 0 || next == node) break;
		node = next;
	}
	// a node with no way on loses: checkQuest flags these
	if (r.outcome == 0 && questChoices(r).empty()) r.outcome = -1;
}

} // namespace

int QuestDef::node(const std::string& id) const
{
	for (int i = 0; i < int(nodes.size()); ++i)
		if (nodes[size_t(i)].id == id) return i;
	return -1;
}

bool parseQuest(const std::string& text, QuestDef& q, std::string* error)
{
	q = QuestDef{};
	std::stringstream ss(text);
	std::string raw;
	int lineNo = 0;
	auto bad = [&](const std::string& what) {
		if (error) *error = "line " + std::to_string(lineNo) + ": " + what;
		return false;
	};
	QuestNode* node = nullptr;
	bool blank = false;
	while (std::getline(ss, raw)) {
		++lineNo;
		if (!raw.empty() && raw.back() == '\r') raw.pop_back();
		const std::string line = trim(raw);
		if (startsWith(line, "#")) continue;
		if (line.empty()) {
			blank = true;
			continue;
		}
		const auto [word, rest] = head(line);
		if (!node) {
			// the header
			if (word == "quest") {
				if (!isName(rest)) return bad("quest needs an id of letters, digits and _");
				q.id = rest;
			} else if (word == "title") q.title = rest;
			else if (word == "blurb") q.blurb = rest;
			else if (word == "where") {
				if (rest == "hub") q.where = ServerKind::Hub;
				else if (rest == "darknet") q.where = ServerKind::Darknet;
				else return bad("where is hub or darknet");
			} else if (word == "reward" || word == "penalty") {
				if (!parseInt(rest, word == "reward" ? q.reward : q.penalty)) return bad(word + " needs a number");
			} else if (word == "var" || word == "hidden") {
				const auto [name, more] = head(rest);
				const auto [start, label] = head(more);
				QuestVar v;
				v.name = name;
				if (!isName(name) || !parseInt(start, v.start)) return bad(word + " NAME START" + (word == "var" ? " LABEL" : ""));
				if (word == "var") {
					if (label.empty()) return bad("var needs a label");
					v.label = label;
				}
				q.vars.push_back(v);
			} else if (word == "rule") {
				const size_t arrow = rest.find("->");
				QuestRule r;
				r.line = lineNo;
				if (arrow == std::string::npos || !parseConds(rest.substr(0, arrow), r.when)) return bad("rule COND -> NODE");
				r.go = trim(rest.substr(arrow + 2));
				if (!isName(r.go)) return bad("rule COND -> NODE");
				q.rules.push_back(r);
			} else if (word == "node") {
				// handled below
			} else return bad("unknown header line '" + word + "'");
			if (word != "node") continue;
		}
		if (word == "node") {
			if (!isName(rest)) return bad("node needs an id");
			if (q.node(rest) >= 0) return bad("node '" + rest + "' twice");
			q.nodes.push_back({});
			node = &q.nodes.back();
			node->id = rest;
			node->line = lineNo;
			blank = false;
			continue;
		}
		if (word == "do") {
			if (!parseEffects(rest, node->enter)) return bad("do EFFECTS, like trust+1 alarm-2");
			continue;
		}
		if (word == "end") {
			if (rest == "win") node->end = 1;
			else if (rest == "lose") node->end = -1;
			else return bad("end win or end lose");
			continue;
		}
		if (startsWith(line, "* ")) {
			QuestChoice c;
			c.line = lineNo;
			std::string body = trim(line.substr(2));
			if (startsWith(body, "[")) {
				const size_t close = body.find(']');
				if (close == std::string::npos || !parseConds(body.substr(1, close - 1), c.when)) return bad("[COND] like [trust >= 2]");
				body = trim(body.substr(close + 1));
			}
			const size_t arrow = body.rfind("->");
			if (arrow == std::string::npos) return bad("a choice needs -> NODE");
			if (!parseTarget(trim(body.substr(arrow + 2)), c)) return bad("-> NODE or -> NODE N% NODE");
			body = trim(body.substr(0, arrow));
			const size_t bar = body.rfind('|');
			if (bar != std::string::npos) {
				if (!parseEffects(body.substr(bar + 1), c.effects)) return bad("effects like trust+1 alarm-2");
				body = trim(body.substr(0, bar));
			}
			if (body.empty()) return bad("a choice needs text");
			c.text = body;
			node->choices.push_back(c);
			continue;
		}
		// text
		if (!node->choices.empty()) return bad("text after the choices");
		if (!node->text.empty()) node->text += blank ? "\n\n" : " ";
		node->text += line;
		blank = false;
	}
	if (q.id.empty()) return bad("no 'quest ID' line");
	if (q.title.empty()) return bad("no title");
	if (q.nodes.empty()) return bad("no nodes");
	return true;
}

std::vector<QuestDef> loadQuests(const std::string& dir, std::vector<std::string>* errors)
{
	std::vector<QuestDef> out;
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
		if (entry.path().extension() != ".quest") continue;
		std::ifstream f(entry.path());
		std::stringstream text;
		text << f.rdbuf();
		QuestDef q;
		std::string error;
		if (parseQuest(text.str(), q, &error)) out.push_back(std::move(q));
		else if (errors) errors->push_back(entry.path().filename().string() + ": " + error);
	}
	if (ec && errors) errors->push_back(dir + ": " + ec.message());
	std::sort(out.begin(), out.end(), [](const QuestDef& a, const QuestDef& b) { return a.id < b.id; });
	return out;
}

std::vector<std::string> checkQuest(const QuestDef& q)
{
	std::vector<std::string> issues;
	std::set<std::string> vars{ "pay", "standing" };
	for (int k = 0; k < kSkills; ++k) vars.insert(skillKey(Skill(k)));
	for (const QuestVar& v : q.vars) vars.insert(v.name);
	auto at = [](int line) { return "line " + std::to_string(line) + ": "; };
	auto checkVar = [&](const std::string& name, int line) {
		if (!vars.count(name)) issues.push_back(at(line) + "unknown counter '" + name + "'");
	};
	auto checkNode = [&](const std::string& id, int line) {
		if (q.node(id) < 0) issues.push_back(at(line) + "no node '" + id + "'");
	};
	for (const QuestRule& r : q.rules) {
		for (const QuestCond& c : r.when) checkVar(c.var, r.line);
		checkNode(r.go, r.line);
	}
	bool win = false;
	for (const QuestNode& n : q.nodes) {
		for (const QuestEffect& e : n.enter) checkVar(e.var, n.line);
		if (n.end == 1) win = true;
		if (n.end == 0 && n.choices.empty()) issues.push_back(at(n.line) + "node '" + n.id + "' has no choices and no end");
		if (n.end != 0 && !n.choices.empty()) issues.push_back(at(n.line) + "ending '" + n.id + "' has choices");
		if (n.end == 0 && !n.choices.empty() &&
			std::all_of(n.choices.begin(), n.choices.end(), [](const QuestChoice& c) { return !c.when.empty(); }))
			issues.push_back(at(n.line) + "every choice of '" + n.id + "' has a condition: it may dead-end");
		if (n.text.empty()) issues.push_back(at(n.line) + "node '" + n.id + "' has no text");
		for (const QuestChoice& c : n.choices) {
			for (const QuestCond& k : c.when) checkVar(k.var, c.line);
			for (const QuestEffect& e : c.effects) checkVar(e.var, c.line);
			checkNode(c.go, c.line);
			if (!c.otherwise.empty()) checkNode(c.otherwise, c.line);
		}
	}
	if (!win) issues.push_back("no 'end win' node");
	// reachability from the first node, through choices and rules
	std::vector<bool> seen(q.nodes.size(), false);
	std::vector<int> todo{ 0 };
	auto push = [&](const std::string& id) {
		const int i = q.node(id);
		if (i >= 0 && !seen[size_t(i)]) todo.push_back(i);
	};
	while (!todo.empty() && !q.nodes.empty()) {
		const int i = todo.back();
		todo.pop_back();
		if (seen[size_t(i)]) continue;
		seen[size_t(i)] = true;
		for (const QuestChoice& c : q.nodes[size_t(i)].choices) {
			push(c.go);
			if (!c.otherwise.empty()) push(c.otherwise);
		}
		for (const QuestRule& r : q.rules) push(r.go);
	}
	for (size_t i = 0; i < q.nodes.size(); ++i)
		if (!seen[i]) issues.push_back(at(q.nodes[i].line) + "nothing leads to node '" + q.nodes[i].id + "'");
	return issues;
}

bool startQuest(World& w, const QuestDef& def, int contract, QuestRun& r, std::string* why)
{
	const int index = findContract(w, contract);
	if (index < 0 || w.contracts[size_t(index)].quest != def.id) {
		if (why) *why = "that job is gone";
		return false;
	}
	if (w.contracts[size_t(index)].holder != w.player && !acceptContract(w, w.player, contract, why)) return false;
	const Contract& c = w.contracts[size_t(index)];
	r = QuestRun{};
	r.def = &def;
	r.contract = contract;
	for (const QuestVar& v : def.vars) r.vars[v.name] = v.start;
	// the player's skills, for choices like [social >= 2]
	for (int k = 0; k < kSkills; ++k) r.vars[skillKey(Skill(k))] = skillLevel(w.me(), Skill(k));
	const Server& s = w.servers[size_t(c.issuer)];
	r.names["server"] = s.name;
	r.names["subnet"] = w.subnets[size_t(s.subnet)].name;
	r.names["player"] = "Ranger";
	r.names["faction"] = factionName(w.me().faction);
	r.rng = Rng(w.rng.next());
	enter(r, 0);
	return true;
}

std::string questText(const QuestRun& r) { return fill(r, r.def->nodes[size_t(r.node)].text); }

std::vector<int> questChoices(const QuestRun& r)
{
	std::vector<int> out;
	if (r.over()) return out;
	const QuestNode& n = r.def->nodes[size_t(r.node)];
	for (int i = 0; i < int(n.choices.size()); ++i)
		if (holds(r.vars, n.choices[size_t(i)].when)) out.push_back(i);
	return out;
}

std::string questChoiceText(const QuestRun& r, int choice) { return fill(r, r.def->nodes[size_t(r.node)].choices[size_t(choice)].text); }

std::string questStatus(const QuestRun& r)
{
	std::string out;
	for (const QuestVar& v : r.def->vars) {
		if (v.label.empty()) continue;
		if (!out.empty()) out += "   ";
		out += v.label + " " + std::to_string(r.vars.at(v.name));
	}
	return out;
}

bool chooseQuest(QuestRun& r, int choice)
{
	const std::vector<int> open = questChoices(r);
	if (std::find(open.begin(), open.end(), choice) == open.end()) return false;
	const QuestChoice& c = r.def->nodes[size_t(r.node)].choices[size_t(choice)];
	r.echo = fill(r, c.text);
	apply(r.vars, c.effects);
	const std::string& to = c.chance >= 100 || r.rng.below(100) < c.chance ? c.go : c.otherwise;
	enter(r, r.def->node(to));
	return true;
}

void jackOut(QuestRun& r)
{
	if (!r.over()) r.outcome = -1;
}

namespace {

int questIssuer(const World& w, const QuestRun& r)
{
	const int index = findContract(w, r.contract);
	return index >= 0 ? w.contracts[size_t(index)].issuer : -1;
}

int questVar(const QuestRun& r, const char* name)
{
	const auto it = r.vars.find(name);
	return it == r.vars.end() ? 0 : it->second;
}

} // namespace

int questCredits(const World& w, const QuestRun& r)
{
	const Agent& me = w.me();
	if (r.outcome <= 0) return -std::min(me.credits, r.def->penalty);
	const int issuer = questIssuer(w, r);
	const int base = std::max(0, r.def->reward + questVar(r, "pay"));
	return int(std::lround(float(base) * rewardFactor(me) * (issuer >= 0 ? jobPayFactor(w, issuer) : 1.f)));
}

QuestStanding questStanding(const World& w, const QuestRun& r)
{
	const int issuer = questIssuer(w, r);
	if (issuer < 0 || issuer >= int(w.servers.size())) return {};
	const Server& s = w.servers[size_t(issuer)];
	const int extra = questVar(r, "standing");
	if (s.kind == ServerKind::Hub) return { serverFaction(w, issuer), (r.outcome > 0 ? kStandQuestWon : kStandQuestLost) + extra };
	// a relay answers to nobody, but the subnet's owner hears what you did there
	return { s.subnet >= 0 ? w.subnets[size_t(s.subnet)].owner : Faction::None, extra };
}

void finishQuest(World& w, QuestRun& r)
{
	jackOut(r);
	const int credits = questCredits(w, r);
	const QuestStanding standing = questStanding(w, r);
	const int index = findContract(w, r.contract);
	if (index >= 0) w.contracts.erase(w.contracts.begin() + index);
	if (std::find(w.questsDone.begin(), w.questsDone.end(), r.def->id) == w.questsDone.end()) w.questsDone.push_back(r.def->id);
	Agent& me = w.me();
	me.credits += credits;
	if (r.outcome > 0) {
		++me.questsWon;
		detail::gainXp(w, me, r.def->where == ServerKind::Darknet ? XpSource::Darknet : XpSource::Contracts, 120);
		w.say(NewsKind::Player, "Console job done: " + r.def->title + ". " + std::to_string(credits) + " credits paid.");
	} else {
		w.say(NewsKind::Player, "Console job failed: " + r.def->title + "." + (credits < 0 ? " It costs you " + std::to_string(-credits) + " credits." : ""));
	}
	detail::shiftStanding(w, standing.faction, standing.delta);
	r.contract = -1;
}

} // namespace cr
