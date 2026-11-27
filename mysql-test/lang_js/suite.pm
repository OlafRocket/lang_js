package My::Suite::Lang_js;

@ISA = qw(My::Suite);

return "No LANG_JS plugin" unless $ENV{LANG_JS_SO};

sub is_default { 1 }

bless { };
