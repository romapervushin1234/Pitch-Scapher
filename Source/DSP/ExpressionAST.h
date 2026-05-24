#pragma once
#include <JuceHeader.h>

// Minimal expression AST for future curve formula parsing [U:LOW]
namespace cpme::dsp {

class ExpressionAST {
public:
    enum class OpType {
        Add, Subtract, Multiply, Divide,
        Pow, Sin, Cos, Exp, Log,
        Constant, Variable, Negate
    };
    
    struct Node {
        OpType op{OpType::Constant};
        double value{0.0};
        int varIndex{-1};
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
        
        Node() = default;
        explicit Node(double v) : op(OpType::Constant), value(v) {}
        explicit Node(int varIdx) : op(OpType::Variable), varIndex(varIdx) {}
        Node(OpType o, std::unique_ptr<Node> l, std::unique_ptr<Node> r)
            : op(o), left(std::move(l)), right(std::move(r)) {}
        Node(OpType o, std::unique_ptr<Node> l)
            : op(o), left(std::move(l)) {}
    };
    
    ExpressionAST() = default;
    ~ExpressionAST() = default;
    
    // Evaluate at given variable values
    [[maybe_unused]] double evaluate(const double* vars, int numVars) const noexcept {
        return root_ ? evaluateNode(*root_, vars, numVars) : 0.0;
    }
    
    // Build constant tree
    void setConstant(double value) {
        root_ = std::make_unique<Node>(value);
    }
    
private:
    std::unique_ptr<Node> root_;
    
    static double evaluateNode(const Node& node, const double* vars, int numVars) noexcept {
        switch (node.op) {
            case OpType::Constant: return node.value;
            case OpType::Variable: 
                return (node.varIndex >= 0 && node.varIndex < numVars) 
                    ? vars[node.varIndex] : 0.0;
            case OpType::Negate: 
                return -evaluateNode(*node.left, vars, numVars);
            case OpType::Add: 
                return evaluateNode(*node.left, vars, numVars) + evaluateNode(*node.right, vars, numVars);
            case OpType::Subtract: 
                return evaluateNode(*node.left, vars, numVars) - evaluateNode(*node.right, vars, numVars);
            case OpType::Multiply: 
                return evaluateNode(*node.left, vars, numVars) * evaluateNode(*node.right, vars, numVars);
            case OpType::Divide: {
                const double denom = evaluateNode(*node.right, vars, numVars);
                return (std::abs(denom) > 1e-12) 
                    ? evaluateNode(*node.left, vars, numVars) / denom 
                    : 0.0;
            }
            case OpType::Pow: 
                return std::pow(evaluateNode(*node.left, vars, numVars),
                               evaluateNode(*node.right, vars, numVars));
            case OpType::Sin: 
                return std::sin(evaluateNode(*node.left, vars, numVars));
            case OpType::Cos: 
                return std::cos(evaluateNode(*node.left, vars, numVars));
            case OpType::Exp: 
                return std::exp(evaluateNode(*node.left, vars, numVars));
            case OpType::Log: 
                return std::log(evaluateNode(*node.left, vars, numVars));
        }
        return 0.0;
    }
};

} // namespace cpme::dsp
